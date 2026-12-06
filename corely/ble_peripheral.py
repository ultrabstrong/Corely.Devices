import asyncio
import time

import aioble

from corely.ble_uart import UART_SERVICE_UUID, UART_RX_UUID, UART_TX_UUID

_ADV_INTERVAL_US = 250_000

_ATT_HEADER = 3
_MIN_MTU = 23


class BleUartPeripheral:
	def __init__(self, name, on_write=None, on_line=None, advertising_action=None,
				 connected_action=None, rx_size=128, line_pause_ms=150, debug=False):
		self.name = name
		self.on_write = on_write
		self.on_line = on_line
		self.advertising_action = advertising_action
		self.connected_action = connected_action
		self.line_pause_ms = line_pause_ms
		self.debug = debug

		self._service = aioble.Service(UART_SERVICE_UUID)
		self._rx = aioble.BufferedCharacteristic(
			self._service, UART_RX_UUID, write=True, capture=True, max_len=rx_size)
		self._tx = aioble.Characteristic(self._service, UART_TX_UUID, read=True, notify=True)
		aioble.register_services(self._service)

		self._connection = None
		self._pending = b""
		self._last_write_ms = 0

	@property
	def is_connected(self):
		return self._connection is not None and self._connection.is_connected()

	def send(self, data):
		if not self.is_connected:
			if self.debug:
				print("BLE Peripheral: send ignored, nothing connected")
			return
		if isinstance(data, str):
			data = data.encode()
		size = (getattr(self._connection, "mtu", None) or _MIN_MTU) - _ATT_HEADER
		for start in range(0, len(data), size):
			self._tx.write(data[start:start + size], send_update=True)
		if self.debug:
			print(f"BLE Peripheral: Sent {len(data)} bytes")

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
				self._connection = connection
				if self.advertising_action:
					self.advertising_action.off()
				if self.connected_action:
					self.connected_action.on()
				if self.debug:
					print("BLE Peripheral: Connected to", connection.device)

				self._pending = b""
				tasks = [asyncio.create_task(self._receive_loop())]
				if self.on_line:
					tasks.append(asyncio.create_task(self._pause_loop()))
				try:
					await connection.disconnected(timeout_ms=None)
				finally:
					for task in tasks:
						task.cancel()
					self._connection = None
					self._pending = b""
					if self.connected_action:
						self.connected_action.off()
					if self.debug:
						print("BLE Peripheral: Disconnected")

	async def _receive_loop(self):
		while True:
			_, data = await self._rx.written()
			if self.debug:
				print(f"BLE Peripheral: Received {len(data)} bytes")
			data = bytes(data)
			if self.on_write:
				self.on_write(data)
			if self.on_line:
				self._take(data)

	def _take(self, data):
		self._pending += data
		self._last_write_ms = time.ticks_ms()
		while True:
			ends = [i for i in (self._pending.find(b"\n"), self._pending.find(b"\r")) if i >= 0]
			if not ends:
				return
			end = min(ends)
			line, self._pending = self._pending[:end], self._pending[end + 1:]
			if line:
				self._emit(line)

	def _emit(self, line):
		self.on_line(line.decode("utf-8", "ignore"))

	async def _pause_loop(self):
		while True:
			await asyncio.sleep_ms(self.line_pause_ms // 3 or 1)
			if self._pending and time.ticks_diff(time.ticks_ms(), self._last_write_ms) >= self.line_pause_ms:
				line, self._pending = self._pending, b""
				self._emit(line)
