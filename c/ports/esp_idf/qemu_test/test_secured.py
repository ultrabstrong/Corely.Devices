import hashlib
import hmac
import struct

import qemu
import test_qemu
from test_qemu import BUILD, CERTS, PAGE, SECURED, NetworkTest, QemuTest

if not SECURED:
    raise SystemExit("these tests need the secured build")

setUpModule = test_qemu.setUpModule

KEY_4_BLOCK = 80 + 32 + 4 * 32
LABEL = b"corely device identity"
PLAIN_IMAGE = BUILD / "corely_devices_qemu_test-unsigned.bin"
SIGNED_IMAGE = BUILD / "corely_devices_qemu_test.bin"
IMAGE_HEADER = 24
SEGMENT_HEADER = 8
SECURE_VERSION_AT = IMAGE_HEADER + SEGMENT_HEADER + 4
CHECKSUM_LINE = 16
BUILT_VERSION = 1


def with_secure_version(image, version):
    changed = bytearray(image)
    old = changed[SECURE_VERSION_AT:SECURE_VERSION_AT + 4]
    new = struct.pack("<I", version)
    changed[SECURE_VERSION_AT:SECURE_VERSION_AT + 4] = new
    end = IMAGE_HEADER
    for _ in range(image[1]):
        end += SEGMENT_HEADER + struct.unpack_from("<I", image, end + 4)[0]
    checksum_at = end | (CHECKSUM_LINE - 1)
    for before, after in zip(old, new):
        changed[checksum_at] ^= before ^ after
    digest_at = checksum_at + 1
    changed[digest_at:digest_at + 32] = hashlib.sha256(changed[:digest_at]).digest()
    return bytes(changed)


class Fuses(QemuTest):
    def test_everything_is_locked(self):
        self.start()
        line = self.board.ask("security", "security ")
        self.assertEqual(line, "security boot=1 release=1 download=1 fixed=1 quiet=0 factory=0 "
                               "revoked=001 version=1 keys=9,10,4h,8h,8h,0")

    def test_the_identity_is_made_from_a_key_that_cannot_be_read(self):
        self.start()
        key = self.efuses.read_bytes()[KEY_4_BLOCK:KEY_4_BLOCK + 32]
        self.assertNotEqual(key, bytes(32))
        seed = self.board.ask("seed", "seed ").split()[1]
        self.assertEqual(seed, hmac.new(key, LABEL, hashlib.sha256).hexdigest())
        self.assertEqual(self.board.ask("key", "key "), "key " + "0" * 64)


class Secrets(QemuTest):
    def test_the_firmware_cannot_be_read_out_of_flash(self):
        words = b"corely_devices_qemu_test"
        self.assertIn(words, SIGNED_IMAGE.read_bytes())
        self.assertNotIn(words, self.flash.read_bytes())

    def test_storage_cannot_be_read_out_of_flash(self):
        self.start()
        self.board.ask("count", "count ")
        self.stop()
        self.assertNotIn(b"counter", self.flash.read_bytes())


class Tampering(QemuTest):
    def assert_never_boots(self):
        self.board = qemu.Board(self.flash, self.efuses)
        with self.assertRaises(qemu.Timeout):
            self.board.wait("boot slot=", 10)

    def test_a_changed_bootloader_never_boots(self):
        self.patch(PAGE, bytes(PAGE))
        self.assert_never_boots()

    def test_a_changed_image_never_boots(self):
        self.patch(test_qemu.APP_0_AT + PAGE, bytes(PAGE))
        self.assert_never_boots()

    def test_an_unencrypted_image_never_boots(self):
        self.patch(test_qemu.APP_0_AT, SIGNED_IMAGE.read_bytes())
        self.assert_never_boots()


class Installs(NetworkTest):
    def install(self, image):
        server = self.https("pinned")
        server.files["/image"] = image
        self.board.send("install %d %s" % (len(image), server.url("/image")))

    def signed(self, image, key):
        unsigned = self.folder / "unsigned.bin"
        output = self.folder / "signed.bin"
        unsigned.write_bytes(image)
        qemu.sign(unsigned, CERTS / (key + "-signing.pem"), output)
        return output.read_bytes()

    def assert_refused(self, image):
        self.install(image)
        self.assertEqual(self.board.wait("install "), "install refused")
        self.assertEqual(self.after("restart")["slot"], "ota_0")

    def assert_installed(self, image):
        self.install(image)
        boot = self.boot()
        self.assertEqual((boot["slot"], boot["trial"], boot["reason"]), ("ota_1", "1", "installed"))
        self.assertEqual(self.board.ask("confirm", "confirm "), "confirm ok")

    def test_the_release_key_is_accepted(self):
        self.assert_installed(SIGNED_IMAGE.read_bytes())

    def test_the_backup_key_is_accepted(self):
        self.assert_installed(self.signed(PLAIN_IMAGE.read_bytes(), "backup"))

    def test_a_stranger_is_refused(self):
        self.assert_refused(self.signed(PLAIN_IMAGE.read_bytes(), "stranger"))

    def test_an_unsigned_image_is_refused(self):
        self.assert_refused(PLAIN_IMAGE.read_bytes())

    def test_an_older_secure_version_is_refused(self):
        older = with_secure_version(PLAIN_IMAGE.read_bytes(), BUILT_VERSION - 1)
        self.assert_refused(self.signed(older, "working"))

    def test_a_newer_secure_version_shuts_the_door_once_confirmed(self):
        newer = with_secure_version(PLAIN_IMAGE.read_bytes(), BUILT_VERSION + 1)
        self.assert_installed(self.signed(newer, "working"))
        self.board.ask("net", "net ")
        self.board.wait("https ")
        self.install(SIGNED_IMAGE.read_bytes())
        self.assertEqual(self.board.wait("install "), "install refused")
