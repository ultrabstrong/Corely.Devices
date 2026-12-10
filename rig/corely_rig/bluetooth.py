import asyncio
import time

from bleak import BleakClient, BleakScanner

from corely_rig.link import Link

UART = "6e40000{}-b5a3-f393-e0a9-e50e24dcca9e"
SERVICE, RECEIVE, TRANSMIT = UART.format(1), UART.format(2), UART.format(3)
COMPANY = 0xFFFF
PAIRING, LISTENING = 1, 2
HEADER_BYTES = 3
FIND_S = 30


class Finder:
	def __init__(self, prefix):
		self._prefix = prefix
		self._seen = {}

	def _heard(self, device, advert):
		entry = self._seen.setdefault(device.address, {})
		entry["device"] = device
		if advert.local_name:
			entry["name"] = advert.local_name
		if COMPANY in advert.manufacturer_data:
			entry["state"] = advert.manufacturer_data[COMPANY][0]

	def _match(self, state):
		for entry in self._seen.values():
			if entry.get("name", "").startswith(self._prefix) and "state" in entry and state in (None, entry["state"]):
				return entry
		return None

	async def find(self, state=None, timeout=FIND_S):
		self._seen.clear()
		end = time.monotonic() + timeout
		async with BleakScanner(self._heard):
			while time.monotonic() < end:
				found = self._match(state)
				if found:
					return found
				await asyncio.sleep(0.1)
		return None


class Phone:
	def __init__(self, finder, state=None):
		self._finder = finder
		self._state = state
		self.client = None

	async def __aenter__(self):
		found = await self._finder.find(self._state)
		if found is None:
			raise TimeoutError("the board is not advertising")
		gone = asyncio.Event()
		self.client = BleakClient(found["device"], disconnected_callback=lambda _: gone.set())
		await self.client.connect()
		try:
			link = Link(self._write, self.client.mtu_size - HEADER_BYTES, gone)
			await self.client.start_notify(TRANSMIT, lambda _, data: link.received(data))
		except BaseException:
			await self.leave()
			raise
		return link

	async def _write(self, data):
		await self.client.write_gatt_char(RECEIVE, data, response=True)

	async def leave(self):
		try:
			await self.client.disconnect()
		except Exception as error:
			print("leaving: {}".format(error), flush=True)

	async def __aexit__(self, *_):
		await self.leave()
