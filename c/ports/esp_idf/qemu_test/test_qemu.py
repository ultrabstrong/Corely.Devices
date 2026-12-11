import os
import re
import shutil
import tempfile
import unittest
import zlib
from pathlib import Path

import qemu

BUILD = Path(os.environ["QEMU_BUILD"])
PAGE = 4096
NVS_AT = 0x11000
NVS_PAGES = 16
NVS_FULL = 0xFFFFFFFC
NVS_CURRENT_FORMAT = 0xFE
NVS_NEWER_FORMAT = 0xFD
APP_0_AT = 0x40000


def fields(line):
    return {name: quoted or plain
            for name, quoted, plain in re.findall(r'(\w+)=(?:"([^"]*)"|(\S*))', line)}


def nvs_header(state, sequence, nvs_format):
    checked = sequence.to_bytes(4, "little") + bytes([nvs_format]) + b"\xff" * 19
    crc = zlib.crc32(checked, 0xFFFFFFFF)
    return state.to_bytes(4, "little") + checked + crc.to_bytes(4, "little")


class QemuTest(unittest.TestCase):
    factory = b""

    def setUp(self):
        self.folder = Path(tempfile.mkdtemp())
        self.addCleanup(shutil.rmtree, self.folder)
        self.flash = self.folder / "flash.bin"
        self.efuses = self.folder / "efuses.bin"
        qemu.merge(BUILD, self.flash)
        self.efuses.write_bytes(qemu.fresh_efuses(self.factory))
        self.board = None
        self.addCleanup(self.stop)

    def start(self):
        self.board = qemu.Board(self.flash, self.efuses)
        return self.boot()

    def stop(self):
        if self.board is not None:
            self.board.close()
            self.board = None

    def boot(self):
        return fields(self.board.wait("boot slot="))

    def after(self, command):
        self.board.send(command)
        return self.boot()

    def patch(self, at, data):
        with self.flash.open("r+b") as flash:
            flash.seek(at)
            flash.write(data)


class Ports(QemuTest):
    def test_every_port_test_passes(self):
        self.start()
        self.assertEqual(self.board.ask("unit", "unit "), "unit 0", "\n".join(self.board.seen))


class Resets(QemuTest):
    def test_a_first_boot_is_a_power_on(self):
        boot = self.start()
        self.assertEqual(boot["reset"], "power_on")
        self.assertEqual(boot["reason"], "")
        self.assertEqual(boot["slot"], "ota_0")
        self.assertEqual(boot["woken"], "0")
        self.assertEqual(self.board.ask("crash", "crash "), "crash none")

    def test_a_restart_says_why(self):
        self.start()
        boot = self.after("restart")
        self.assertEqual((boot["reset"], boot["reason"]), ("restart", "asked to"))

    def test_a_reason_is_told_once(self):
        self.start()
        self.after("restart")
        boot = self.after("abort")
        self.assertEqual(boot["reset"], "panic")
        self.assertNotEqual(boot["reason"], "asked to")

    def test_kept_memory_survives_a_restart(self):
        first = self.start()
        second = self.after("restart")
        self.assertEqual((first["kept"], second["kept"]), ("1", "2"))

    def test_an_abort_leaves_a_crash(self):
        self.start()
        boot = self.after("abort")
        self.assertEqual(boot["reset"], "panic")
        self.assertIn("abort()", boot["reason"])
        self.assertIn("task=main", self.board.ask("crash", "crash "))

    def test_a_fault_leaves_a_crash_until_it_is_forgotten(self):
        self.start()
        boot = self.after("fault")
        self.assertEqual((boot["reset"], boot["reason"]), ("panic", "fault"))
        crash = fields(self.board.ask("crash", "crash "))
        self.assertEqual(crash["task"], "main")
        self.assertGreater(int(crash["frames"]), 0)
        self.after("restart")
        self.assertIn("task=main", self.board.ask("crash", "crash "))
        self.board.ask("forget", "forgot")
        self.assertEqual(self.board.ask("crash", "crash "), "crash none")

    def test_the_watchdog_restarts_a_board_that_stops_feeding_it(self):
        self.start()
        self.board.send("hang")
        self.assertEqual(self.board.wait("watchdog"), "watchdog ok")
        self.board.wait("fed")
        self.assertEqual(self.boot()["reset"], "watchdog")


class Storage(QemuTest):
    def test_the_store_and_the_seed_survive_the_power_going(self):
        self.start()
        self.assertEqual(self.board.ask("count", "count "), "count 1 ok")
        seed = self.board.ask("seed", "seed ")
        self.stop()
        boot = self.start()
        self.assertEqual(boot["records"], "0")
        self.assertEqual(self.board.ask("count", "count "), "count 2 ok")
        self.assertEqual(self.board.ask("seed", "seed "), seed)

    def test_two_boards_have_different_seeds(self):
        self.start()
        first = self.board.ask("seed", "seed ")
        self.stop()
        qemu.merge(BUILD, self.flash)
        self.start()
        self.assertNotEqual(self.board.ask("seed", "seed "), first)

    def test_storage_with_no_free_page_is_erased_and_works(self):
        for page in range(NVS_PAGES):
            self.patch(NVS_AT + page * PAGE, nvs_header(NVS_FULL, page, NVS_CURRENT_FORMAT))
        self.assertEqual(self.start()["records"], "1")
        self.assertEqual(self.board.ask("count", "count "), "count 1 ok")

    def test_storage_in_a_newer_format_is_never_erased(self):
        header = nvs_header(NVS_FULL, 0, NVS_NEWER_FORMAT)
        self.patch(NVS_AT, header)
        self.assertEqual(self.start()["records"], "2")
        self.assertIn("count 1 state",
                      self.board.ask("count", "count "))
        self.stop()
        self.assertEqual(self.flash.read_bytes()[NVS_AT:NVS_AT + len(header)], header)

    def test_an_unwritten_factory_block_is_not_found(self):
        self.start()
        self.assertIn("not_found", self.board.ask("factory", "factory "))


class Factory(QemuTest):
    factory = bytes(range(1, 26))

    def test_the_factory_block_is_read(self):
        self.start()
        self.assertEqual(self.board.ask("factory", "factory "), "factory " + self.factory.hex())


class Updates(QemuTest):
    def updated(self):
        self.start()
        boot = self.after("update")
        self.assertEqual((boot["slot"], boot["trial"], boot["reason"]), ("ota_1", "1", "updated"))

    def test_a_confirmed_update_stays(self):
        self.updated()
        self.assertEqual(self.board.ask("confirm", "confirm "), "confirm ok")
        boot = self.after("restart")
        self.assertEqual((boot["slot"], boot["trial"]), ("ota_1", "0"))

    def test_a_second_update_goes_back_to_the_first_slot(self):
        self.updated()
        self.board.ask("confirm", "confirm ")
        self.assertEqual(self.after("update")["slot"], "ota_0")

    def test_a_trial_that_is_given_up_goes_back_and_says_why(self):
        self.updated()
        boot = self.after("back")
        self.assertEqual((boot["slot"], boot["trial"], boot["reason"]),
                         ("ota_0", "0", "the trial failed"))

    def test_a_trial_that_crashes_goes_back(self):
        self.updated()
        boot = self.after("fault")
        self.assertEqual((boot["slot"], boot["reset"]), ("ota_0", "panic"))

    def test_a_trial_that_hangs_goes_back(self):
        self.updated()
        boot = self.after("hang")
        self.assertEqual((boot["slot"], boot["reset"]), ("ota_0", "watchdog"))

    def test_a_trial_that_loses_power_goes_back(self):
        self.updated()
        self.stop()
        self.assertEqual(self.start()["slot"], "ota_0")

    def test_a_trial_cannot_start_another_update(self):
        self.updated()
        self.assertIn("state", self.board.ask("update", "update "))

    def test_the_image_that_comes_back_reads_what_the_trial_stored(self):
        self.start()
        self.board.ask("count", "count ")
        self.after("update")
        self.assertEqual(self.board.ask("count", "count "), "count 2 ok")
        boot = self.after("back")
        self.assertEqual((boot["slot"], boot["records"]), ("ota_0", "0"))
        self.assertEqual(self.board.ask("count", "count "), "count 3 ok")

    def test_a_board_that_was_not_updated_does_not_go_back(self):
        self.start()
        self.board.ask("back", "stayed")

    def test_a_damaged_image_is_refused(self):
        self.start()
        self.assertIn("refused", self.board.ask("damaged", "damaged "))
        self.assertIn("state", self.board.wait("try "))
        self.assertEqual(self.after("restart")["slot"], "ota_0")

    def test_an_update_survives_damage_to_the_image_it_replaced(self):
        self.updated()
        self.board.ask("confirm", "confirm ")
        self.stop()
        self.patch(APP_0_AT + PAGE, b"\x00" * PAGE)
        self.assertEqual(self.start()["slot"], "ota_1")


if __name__ == "__main__":
    unittest.main(verbosity=2)
