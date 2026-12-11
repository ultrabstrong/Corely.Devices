import os
import re
import shutil
import tempfile
import time
import unittest
import zlib
from pathlib import Path

import qemu
import servers

BUILD = Path(os.environ["QEMU_BUILD"])
CERTS = Path(os.environ["QEMU_CERTS"])
SECURED = os.environ.get("QEMU_SECURED") == "1"
SOME_TIME = 1796774400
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


def make_template():
    return qemu.Template(BUILD, CERTS if SECURED else None)


def setUpModule():
    global template
    template = make_template()
    unittest.addModuleCleanup(template.remove)


class QemuTest(unittest.TestCase):

    def setUp(self):
        self.folder = Path(tempfile.mkdtemp())
        self.addCleanup(shutil.rmtree, self.folder)
        self.flash = self.folder / "flash.bin"
        self.efuses = self.folder / "efuses.bin"
        template.copy(self.flash, self.efuses)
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
        other = make_template()
        self.addCleanup(other.remove)
        other.copy(self.flash, self.efuses)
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

    def test_the_factory_block_is_read(self):
        data = bytes(range(1, 26))
        with self.efuses.open("r+b") as fuses:
            fuses.seek(qemu.USER_BLOCK)
            fuses.write(data)
        self.start()
        self.assertEqual(self.board.ask("factory", "factory "), "factory " + data.hex())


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


class NetworkTest(QemuTest):
    def setUp(self):
        super().setUp()
        self.dns = self.serve(servers.Dns())
        self.start()
        self.board.ask("net", "net ")
        self.assertEqual(self.board.wait("https "), "https ok")

    def serve(self, server):
        self.addCleanup(server.close)
        return server

    def https(self, chain):
        return self.serve(servers.Https(CERTS, chain))


class Network(NetworkTest):
    def ask(self, command, url):
        return fields(self.board.ask("%s %s" % (command, url), "answer "))

    def test_a_pinned_host_answers(self):
        answer = self.ask("get", self.https("pinned").url("/hello"))
        self.assertEqual(answer["status"], "ok")
        self.assertEqual((answer["code"], answer["body"], answer["note"]),
                         ("200", "hello", "noted"))

    def test_a_body_and_headers_are_sent(self):
        answer = self.ask("post", self.https("pinned").url("/"))
        self.assertEqual((answer["code"], answer["body"]), ("201", "board from the board"))

    def test_a_chunked_answer_is_joined(self):
        self.assertEqual(self.ask("get", self.https("pinned").url("/chunked"))["body"], "in two go")

    def test_a_host_with_another_root_is_refused(self):
        for chain in ("public", "stranger"):
            self.assertEqual(self.ask("get", self.https(chain).url("/hello"))["status"], "auth")

    def test_a_host_with_another_name_is_refused(self):
        url = self.https("pinned").url("/hello", "another.test")
        self.assertEqual(self.ask("get", url)["status"], "auth")

    def test_public_roots_reach_a_public_host_and_no_stranger(self):
        self.assertEqual(self.ask("public", self.https("public").url("/hello"))["status"], "ok")
        self.assertEqual(self.ask("public", self.https("stranger").url("/hello"))["status"], "auth")

    def test_a_public_name_is_checked_too(self):
        url = self.https("public").url("/hello", "another.test")
        self.assertEqual(self.ask("public", url)["status"], "auth")

    def test_pinned_roots_come_back_after_public_ones(self):
        url = self.https("public").url("/hello")
        self.assertEqual(self.ask("public", url)["status"], "ok")
        self.assertEqual(self.ask("get", url)["status"], "auth")

    def test_a_redirect_is_not_followed(self):
        self.assertEqual(self.ask("get", self.https("pinned").url("/redirect"))["code"], "302")

    def test_a_big_body_goes_to_a_sink_and_not_a_buffer(self):
        url = self.https("pinned").url("/big")
        self.assertEqual(self.ask("get", url)["status"], "too_large")
        answer = self.ask("sink", url)
        self.assertEqual((answer["status"], answer["sunk"]), ("ok", str(servers.BIG)))

    def test_a_host_that_goes_quiet_times_out(self):
        self.assertEqual(self.ask("get", self.https("pinned").url("/silent"))["status"], "timeout")
        self.assertEqual(self.ask("get", self.serve(servers.Silent()).url())["status"], "timeout")

    def test_a_host_that_is_not_there_has_no_link(self):
        self.assertEqual(self.ask("get", "https://nowhere.test/")["status"], "no_link")
        self.assertEqual(self.ask("get", "https://device.test:9/")["status"], "no_link")

    def test_a_bad_address_is_refused(self):
        self.assertEqual(self.ask("get", "http://device.test/")["status"], "invalid")

    def test_one_request_at_a_time(self):
        url = self.serve(servers.Silent()).url()
        answer = fields(self.board.ask("together " + url, "together "))
        self.assertEqual((answer["first"], answer["second"]), ("ok", "state"))
        self.assertEqual(self.board.wait("finished "), "finished timeout")

    def test_requests_give_back_their_memory(self):
        url = self.https("pinned").url("/hello")
        self.ask("get", url)
        time.sleep(1)
        before = int(self.board.ask("heap", "heap ").split()[1])
        for _ in range(10):
            self.assertEqual(self.ask("get", url)["status"], "ok")
        self.ask("get", self.https("stranger").url("/hello"))
        time.sleep(1)
        after = int(self.board.ask("heap", "heap ").split()[1])
        self.assertGreater(after, before - 2048)

    def test_the_time_is_heard(self):
        self.serve(servers.Ntp(SOME_TIME))
        self.assertEqual(self.board.ask("time", "heard "), "heard %d" % SOME_TIME)

    def test_the_time_is_asked_for_again_when_an_answer_is_lost(self):
        self.serve(servers.Ntp(SOME_TIME)).lose = 2
        self.assertEqual(self.board.ask("time", "heard "), "heard %d" % SOME_TIME)

    def test_a_forged_time_is_ignored(self):
        self.serve(servers.Ntp(SOME_TIME)).forge = True
        self.assertEqual(self.board.ask("time", "heard "), "heard %d" % SOME_TIME)

    def test_a_server_that_never_answers_is_given_up(self):
        ntp = self.serve(servers.Ntp(SOME_TIME))
        ntp.lose = 99
        self.board.ask("time", "time ok")
        with self.assertRaises(qemu.Timeout):
            self.board.wait("heard ", 10)
        self.assertEqual(ntp.asked, 3)


if __name__ == "__main__":
    unittest.main(verbosity=2)
