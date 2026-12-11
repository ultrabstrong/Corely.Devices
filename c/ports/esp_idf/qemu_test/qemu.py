import queue
import shutil
import subprocess
import tempfile
import threading
import time
from pathlib import Path

FLASH_BYTES = 4 * 1024 * 1024
EFUSE_BYTES = 1024
CHIP_BLOCK = 24
USER_BLOCK = 80
BOOT_SECONDS = 30


class Timeout(Exception):
    pass


def fresh_efuses():
    fuses = bytearray(EFUSE_BYTES)
    fuses[CHIP_BLOCK + 14] = 1 << 2
    fuses[CHIP_BLOCK + 23] = 1
    return bytes(fuses)


class Template:
    def __init__(self, build, certs=None):
        self.build = Path(build)
        self.certs = certs
        self.folder = Path(tempfile.mkdtemp())
        self.flash = self.folder / "flash.bin"
        self.efuses = self.folder / "efuses.bin"
        self.efuses.write_bytes(fresh_efuses())
        self._merge(["0x0", self._bootloader()] if certs else [])
        if certs:
            board = Board(self.flash, self.efuses)
            board.wait("boot slot=", BOOT_SECONDS * 2)
            board.ask("seed", "seed ")
            board.close()

    def _bootloader(self):
        output = self.folder / "bootloader.bin"
        sign(self.build / "bootloader" / "bootloader.bin", self.certs / "backup-signing.pem",
             output, "--append-signatures")
        return str(output)

    def _merge(self, extra):
        subprocess.run(
            ["python", "-m", "esptool", "--chip=esp32c3", "merge-bin",
             "--output=%s" % self.flash, "--pad-to-size=4MB", *extra, "@flash_args"],
            cwd=self.build, check=True, stdout=subprocess.DEVNULL)

    def copy(self, flash, efuses):
        shutil.copy(self.flash, flash)
        shutil.copy(self.efuses, efuses)

    def remove(self):
        shutil.rmtree(self.folder)


def sign(image, key, output, *options):
    subprocess.run(
        ["python", "-m", "espsecure", "sign-data", "--version", "2", "--keyfile", str(key),
         "--output", str(output), *options, str(image)],
        check=True, stdout=subprocess.DEVNULL)


class Board:
    def __init__(self, flash, efuses):
        self.lines = queue.Queue()
        self.seen = []
        self.process = subprocess.Popen(
            ["qemu-system-riscv32", "-M", "esp32c3", "-nographic", "-monitor", "none",
             "-serial", "stdio",
             "-drive", "file=%s,if=mtd,format=raw" % flash,
             "-drive", "file=%s,if=none,format=raw,id=efuse" % efuses,
             "-global", "driver=nvram.esp32c3.efuse,property=drive,value=efuse",
             "-nic", "user,model=open_eth"],
            stdin=subprocess.PIPE, stdout=subprocess.PIPE, stderr=subprocess.STDOUT)
        self.reader = threading.Thread(target=self._read, daemon=True)
        self.reader.start()

    def _read(self):
        for raw in self.process.stdout:
            self.lines.put(raw.decode("utf-8", "replace").strip())

    def wait(self, start, seconds=BOOT_SECONDS):
        until = time.monotonic() + seconds
        while True:
            try:
                line = self.lines.get(timeout=max(0.01, until - time.monotonic()))
            except queue.Empty:
                raise Timeout("no line starting %r; the last were:\n%s"
                              % (start, "\n".join(self.seen[-40:])))
            self.seen.append(line)
            if line.startswith(start):
                return line

    def send(self, command):
        self.process.stdin.write(command.encode() + b"\n")
        self.process.stdin.flush()

    def ask(self, command, answer, seconds=BOOT_SECONDS):
        self.send(command)
        return self.wait(answer, seconds)

    def close(self):
        self.process.kill()
        self.process.wait()
        self.reader.join()
        self.process.stdin.close()
        self.process.stdout.close()
