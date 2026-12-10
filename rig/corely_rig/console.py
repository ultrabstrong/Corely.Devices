import re
import threading
import time

import serial
from serial.tools import list_ports

RECONNECT_S = 0.3
HEAP = re.compile(r"heap (\d+)")


class Console:
	def __init__(self, vendor):
		self._vendor = vendor
		self._port = None
		self._stopped = threading.Event()
		self.lines = []
		threading.Thread(target=self._run, daemon=True).start()

	def _ports(self):
		return [p.device for p in list_ports.comports() if p.vid == self._vendor]

	def _run(self):
		while not self._stopped.is_set():
			try:
				ports = self._ports()
				if ports:
					self._listen(ports[0])
			except (OSError, serial.SerialException):
				self._port = None
			self._stopped.wait(RECONNECT_S)

	def _listen(self, name):
		with serial.Serial(name, timeout=RECONNECT_S) as port:
			self._port = port
			while not self._stopped.is_set():
				line = port.readline().decode(errors="replace").rstrip()
				if line:
					self.lines.append(line)
					print("board: {}".format(line), flush=True)

	def press(self, key, timeout=20):
		end = time.monotonic() + timeout
		while time.monotonic() < end:
			try:
				if self._port:
					self._port.write(key.encode())
					return
			except (OSError, serial.SerialException):
				self._port = None
			time.sleep(RECONNECT_S)
		raise TimeoutError("the board has no console")

	def wait_for(self, pattern, since, timeout):
		end = time.monotonic() + timeout
		while time.monotonic() < end:
			for line in self.lines[since:]:
				found = re.search(pattern, line)
				if found:
					return found
			time.sleep(0.1)
		raise TimeoutError("the board never said {}".format(pattern))

	def heap(self):
		since = len(self.lines)
		self.press("s")
		return int(self.wait_for(HEAP, since, 10).group(1))

	def close(self):
		self._stopped.set()
