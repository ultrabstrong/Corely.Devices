import queue
import subprocess
import threading
import time

FLASH_BYTES = 4 * 1024 * 1024
EFUSE_BYTES = 1024
CHIP_BLOCK = 24
USER_BLOCK = 80
BOOT_SECONDS = 30


class Timeout(Exception):
    pass


def fresh_efuses(factory=b""):
    fuses = bytearray(EFUSE_BYTES)
    fuses[CHIP_BLOCK + 14] = 1 << 2
    fuses[CHIP_BLOCK + 23] = 1
    fuses[USER_BLOCK:USER_BLOCK + len(factory)] = factory
    return bytes(fuses)


def merge(build, flash):
    subprocess.run(
        ["python", "-m", "esptool", "--chip=esp32c3", "merge-bin", "--output=%s" % flash.resolve(),
         "--pad-to-size=4MB", "@flash_args"],
        cwd=build, check=True, stdout=subprocess.DEVNULL)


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
