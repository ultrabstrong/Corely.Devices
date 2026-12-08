import asyncio

registered_services = []

next_connection = None
advertise_calls = []


def reset():
	global next_connection
	from aioble.server import BaseCharacteristic
	BaseCharacteristic._capture_queue.clear()
	registered_services.clear()
	advertise_calls.clear()
	next_connection = None


class Characteristic:
	def __init__(self, service, uuid, read=False, write=False, notify=False, indicate=False, capture=False):
		self.service = service
		self.uuid = uuid
		self.can_read = read
		self.can_write = write
		self.can_notify = notify
		self.can_indicate = indicate
		self.indicated = []
		self.indicate_fails = 0
		self.indicate_hangs = False
		self.capture = capture
		self.written_values = []
		self.local_value = None
		self.notified = False
		self._incoming = []
		self._event = asyncio.Event()

	def write(self, data, send_update=False):
		self.local_value = data
		self.notified = send_update
		self.written_values.append(data)

	async def indicate(self, connection, data=None, timeout_ms=1000):
		if not self.can_indicate:
			raise ValueError("Not supported")
		if not connection.is_connected():
			raise ValueError("Not connected")
		if self.indicate_hangs:
			await asyncio.sleep_ms(timeout_ms)
			raise asyncio.TimeoutError()
		if self.indicate_fails:
			self.indicate_fails -= 1
			raise asyncio.TimeoutError()
		await asyncio.sleep(0)
		self.indicated.append(bytes(data))

	async def written(self):
		while not self._incoming:
			self._event.clear()
			await self._event.wait()
		return self._incoming.pop(0)

	def client_writes(self, connection, data):
		self._incoming.append((connection, data))
		self._event.set()


class BufferedCharacteristic(Characteristic):
	def __init__(self, *args, max_len=20, append=False, **kwargs):
		super().__init__(*args, **kwargs)
		self.max_len = max_len


class Service:
	def __init__(self, uuid):
		self.uuid = uuid


class Connection:
	def __init__(self, device='fake-device'):
		self.device = device
		self._connected = True
		self._disconnected = asyncio.Event()
		self.entered = False
		self.exited = False
		self.mtu = None
		self.disconnect_calls = 0

	def is_connected(self):
		return self._connected

	async def disconnect(self, timeout_ms=2000):
		self.disconnect_calls += 1
		self.drop()

	async def disconnected(self, timeout_ms=None):
		await self._disconnected.wait()

	def drop(self):
		self._connected = False
		self._disconnected.set()

	async def __aenter__(self):
		self.entered = True
		return self

	async def __aexit__(self, *args):
		self.exited = True
		self._connected = False


def register_services(*services):
	registered_services.extend(services)


async def advertise(interval_us, name=None, services=None, **kwargs):
	advertise_calls.append({'interval_us': interval_us, 'name': name, 'services': services})
	await asyncio.sleep(0)
	return next_connection


def stop():
	pass
