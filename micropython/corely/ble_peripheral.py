import asyncio
import time

import aioble

try:
	from aioble.server import BaseCharacteristic as _CaptureOwner
except ImportError:
	_CaptureOwner = None

from corely.ble_uart import UART_SERVICE_UUID, UART_RX_UUID, UART_TX_UUID

_ADV_INTERVAL_US = 250_000

_ATT_HEADER = 3
_MIN_MTU = 23
MAX_CHUNK = 244
INDICATE_TIMEOUT_MS = 2000
MAX_QUEUED_BYTES = 16384
STALLS_BEFORE_STUCK = 2
MAX_LINE_BYTES = 1024


class BleUartPeripheral:
	def __init__(self, name, on_write=None, on_line=None, advertising_action=None,
				 connected_action=None, rx_size=128, line_pause_ms=150, on_stuck=None,
				 indicate_timeout_ms=INDICATE_TIMEOUT_MS, max_line_bytes=MAX_LINE_BYTES, debug=False):
		self.name = name
		self.on_write = on_write
		self.on_line = on_line
		self.advertising_action = advertising_action
		self.connected_action = connected_action
		self.line_pause_ms = line_pause_ms
		self.max_line_bytes = max_line_bytes
		self.on_stuck = on_stuck
		self.indicate_timeout_ms = indicate_timeout_ms
		self.debug = debug

		self._service = aioble.Service(UART_SERVICE_UUID)
		self._rx = aioble.BufferedCharacteristic(
			self._service, UART_RX_UUID, write=True, capture=True, max_len=rx_size)
		self._tx = aioble.Characteristic(self._service, UART_TX_UUID, indicate=True)
		aioble.register_services(self._service)

		self._connection = None
		self._pending = b""
		self._overflowed = False
		self._last_write_ms = 0
		self._outgoing = []
		self._queued = 0
		self._ready = asyncio.Event()
		self.stalls = 0
		self.sent_chunks = 0

	@property
	def is_connected(self):
		return self._connection is not None and self._connection.is_connected()

	def send(self, data):
		if not self.is_connected:
			if self.debug:
				print("BLE Peripheral: send ignored, nothing connected")
			return False
		if isinstance(data, str):
			data = data.encode()
		if self._queued + len(data) > MAX_QUEUED_BYTES:
			if self.debug:
				print("BLE Peripheral: reply queue full, ending the connection")
			self.disconnect()
			return False
		size = min((getattr(self._connection, "mtu", None) or _MIN_MTU) - _ATT_HEADER, MAX_CHUNK)
		for start in range(0, len(data), size):
			self._outgoing.append(data[start:start + size])
		self._queued += len(data)
		self._ready.set()
		return True

	def disconnect(self):
		connection = self._connection
		if connection is not None:
			asyncio.create_task(connection.disconnect())

	async def run(self):
		while True:
			if self.advertising_action:
				self.advertising_action.on()
			if self.debug:
				print(f"BLE Peripheral: Advertising as '{self.name}'")

			connection = await aioble.advertise(
				_ADV_INTERVAL_US,
				name=self.name,
				services=[UART_SERVICE_UUID],
			)

			if connection is None:
				if self.advertising_action:
					self.advertising_action.off()
				if self.debug:
					print("BLE Peripheral: Advertising stopped")
				return

			async with connection:
				self._fresh()
				self._connection = connection
				if self.advertising_action:
					self.advertising_action.off()
				if self.connected_action:
					self.connected_action.on()
				if self.debug:
					print("BLE Peripheral: Connected to", connection.device)

				tasks = [asyncio.create_task(self._receive_loop(connection)),
						 asyncio.create_task(self._send_loop(connection))]
				if self.on_line and self.line_pause_ms:
					tasks.append(asyncio.create_task(self._pause_loop()))
				try:
					await connection.disconnected(timeout_ms=None)
				finally:
					for task in tasks:
						task.cancel()
					self._connection = None
					self._fresh()
					if self.connected_action:
						self.connected_action.off()
					if self.debug:
						print("BLE Peripheral: Disconnected")

	def _fresh(self):
		self._pending = b""
		self._overflowed = False
		self._outgoing = []
		self._queued = 0
		self._ready = asyncio.Event()
		queue = _capture_queue()
		if queue is not None:
			while queue:
				queue.popleft()

	async def _send_loop(self, connection):
		while True:
			if not self._outgoing:
				self._ready.clear()
				await self._ready.wait()
				continue
			chunk = self._outgoing.pop(0)
			self._queued = max(0, self._queued - len(chunk))
			try:
				await self._tx.indicate(connection, chunk, timeout_ms=self.indicate_timeout_ms)
			except asyncio.CancelledError:
				raise
			except Exception as e:
				self._stalled(e)
				return
			self.stalls = 0
			self.sent_chunks += 1

	def _stalled(self, error):
		self.stalls += 1
		if self.debug:
			print(f"BLE Peripheral: indication failed ({error!r}), ending the connection")
		self._outgoing = []
		self._queued = 0
		if self.stalls >= STALLS_BEFORE_STUCK and self.on_stuck:
			self.on_stuck(error)
		self.disconnect()

	async def _receive_loop(self, connection):
		while True:
			sender, data = await self._rx.written()
			if sender is not connection:
				continue
			if self.debug:
				print(f"BLE Peripheral: Received {len(data)} bytes")
			data = bytes(data)
			if self.on_write:
				self.on_write(data)
			if self.on_line:
				self._take(data)

	def _take(self, data):
		self._last_write_ms = time.ticks_ms()
		if self._overflowed:
			end = _line_end(data)
			if end < 0:
				return
			self._end_pending()
			data = data[end + 1:]
		self._pending += data
		while True:
			end = _line_end(self._pending)
			if end < 0:
				break
			line, self._pending = self._pending[:end], self._pending[end + 1:]
			if line:
				self._emit(line)
		if len(self._pending) > self.max_line_bytes:
			self._pending = self._pending[:self.max_line_bytes]
			self._overflowed = True

	def _end_pending(self):
		line, self._pending = self._pending, b""
		self._overflowed = False
		if line:
			self._emit(line)

	def _emit(self, line):
		self.on_line(line[:self.max_line_bytes].decode("utf-8", "ignore"))

	async def _pause_loop(self):
		while True:
			await asyncio.sleep_ms(self.line_pause_ms // 3 or 1)
			if _capture_queue():
				continue
			if self._pending and time.ticks_diff(time.ticks_ms(), self._last_write_ms) >= self.line_pause_ms:
				self._end_pending()


def _line_end(data):
	ends = [i for i in (data.find(b"\n"), data.find(b"\r")) if i >= 0]
	return min(ends) if ends else -1


def _capture_queue():
	return getattr(_CaptureOwner, "_capture_queue", None)


def guard_irq(on_error):
	import aioble.core as core

	handler = core.ble_irq

	def guarded(event, data):
		try:
			return handler(event, data)
		except Exception as e:
			on_error(e)

	core.ble.irq(guarded)
	return guarded
