import asyncio
import logging
import network
import time

from corely.action import Action, TaskAction

log = logging.getLogger("corely.wifi")


class WiFiConnection:
	def __init__(self, ssid, password, debug=False):
		self.ssid = ssid
		self.password = password
		self.debug = debug
		self.wlan = network.WLAN(network.STA_IF)
		self.connecting = False

	async def connect(self, timeout_ms=10000):
		if not self.has_credentials:
			print("WiFi credentials not loaded")
			return False

		self.wlan.active(True)

		if self.wlan.isconnected():
			if self.debug:
				print(f"Already connected! IP: {self.ip()}")
			return True

		if self.debug:
			print(f"Connecting to {self.ssid}...")

		self.connecting = True
		try:
			self.wlan.connect(self.ssid, self.password)
			start = time.ticks_ms()
			while not self.wlan.isconnected():
				if time.ticks_diff(time.ticks_ms(), start) >= timeout_ms:
					print("Failed to connect to WiFi (timeout)")
					return False
				await asyncio.sleep_ms(200)
			if self.debug:
				print(f"Connected! IP: {self.ip()}")
			return True
		finally:
			self.connecting = False

	def disconnect(self, radio_off=False):
		self.wlan.disconnect()
		if radio_off:
			self.wlan.active(False)
		if self.debug:
			print("Disconnected from WiFi")

	@property
	def has_credentials(self):
		return bool(self.ssid and self.password)

	def set_credentials(self, ssid, password):
		self.ssid = ssid
		self.password = password
		if self.wlan.active():
			self.wlan.disconnect()

	def is_connecting(self):
		return self.connecting

	def is_connected(self):
		return self.wlan.active() and self.wlan.isconnected()

	def ip(self):
		if self.is_connected():
			return self.wlan.ifconfig()[0]
		return None


class WiFiConnectAction(TaskAction):
	def __init__(self, wifi_connection, timeout_ms=10000, debug=False):
		super().__init__()
		self.wifi = wifi_connection
		self.timeout_ms = timeout_ms
		self.debug = debug

	async def run(self):
		if self.debug:
			print("WiFiConnectAction: Starting connection...")
		await self.wifi.connect(timeout_ms=self.timeout_ms)


class WiFiDisconnectAction(Action):
	def __init__(self, wifi_connection, debug=False):
		self.wifi = wifi_connection
		self.debug = debug

	def on(self):
		if self.debug:
			print("WiFiDisconnectAction: Disconnecting...")
		self.wifi.disconnect()

	def off(self):
		pass


class WiFiStayConnected(TaskAction):
	def __init__(self, wifi_connection, on_connect=None, timeout_ms=15000,
				 retry_ms=5000, max_retry_ms=300000, poll_ms=2000):
		super().__init__()
		self.wifi = wifi_connection
		self.on_connect = on_connect
		self.timeout_ms = timeout_ms
		self.retry_ms = retry_ms
		self.max_retry_ms = max_retry_ms
		self.poll_ms = poll_ms
		self.failures = 0

	async def run(self):
		joined = False
		while True:
			if self.wifi.is_connected():
				if not joined:
					joined = True
					if self.failures:
						log.info("WiFi joined %s after %d failed tries", self.wifi.ssid, self.failures)
					else:
						log.info("WiFi joined %s", self.wifi.ssid)
					self.failures = 0
					if self.on_connect:
						self.on_connect()
				await asyncio.sleep_ms(self.poll_ms)
				continue

			if joined:
				joined = False
				log.warning("WiFi lost %s", self.wifi.ssid)

			if not self.wifi.has_credentials:
				await asyncio.sleep_ms(self.poll_ms)
				continue

			if await self.wifi.connect(timeout_ms=self.timeout_ms):
				continue
			self.failures += 1
			if self.failures == 1:
				log.warning("WiFi cannot reach %s, retrying", self.wifi.ssid)
			await self._wait(self.backoff_ms())

	async def _wait(self, ms):
		credentials = (self.wifi.ssid, self.wifi.password)
		start = time.ticks_ms()
		while time.ticks_diff(time.ticks_ms(), start) < ms:
			await asyncio.sleep_ms(min(self.poll_ms, ms))
			if (self.wifi.ssid, self.wifi.password) != credentials:
				self.failures = 0
				return

	def backoff_ms(self):
		return min(self.retry_ms << min(self.failures - 1, 16), self.max_retry_ms)

	def cleanup(self):
		self.failures = 0
		self.wifi.connecting = False
		try:
			self.wifi.disconnect(radio_off=True)
		except OSError:
			pass


class WiFiMonitor:
	STATE_DISCONNECTED = 'disconnected'
	STATE_CONNECTING = 'connecting'
	STATE_CONNECTED = 'connected'
	STATE_NO_INTERNET = 'no_internet'

	def __init__(self, wifi_connection,
				 connected_action=None,
				 disconnected_action=None,
				 connecting_action=None,
				 no_internet_action=None,
				 check_interval_ms=5000,
				 timeout_ms=2000,
				 poll_ms=250,
				 test_host='8.8.8.8',
				 test_port=53,
				 debug=False):
		self.wifi = wifi_connection
		self.connected_action = connected_action
		self.disconnected_action = disconnected_action
		self.connecting_action = connecting_action if connecting_action else no_internet_action
		self.no_internet_action = no_internet_action
		self.check_interval_ms = check_interval_ms
		self.timeout_ms = timeout_ms
		self.poll_ms = poll_ms
		self.test_host = test_host
		self.test_port = test_port
		self.debug = debug
		self.current_state = None

	async def run(self):
		last_check = None

		while True:
			if self.wifi.is_connecting():
				self._transition_to(self.STATE_CONNECTING)
				last_check = None
			elif not self.wifi.is_connected():
				self._transition_to(self.STATE_DISCONNECTED)
				last_check = None
			else:
				now = time.ticks_ms()
				due = last_check is None or time.ticks_diff(now, last_check) >= self.check_interval_ms
				if due:
					online = await self._has_internet()
					self._transition_to(self.STATE_CONNECTED if online else self.STATE_NO_INTERNET)
					last_check = time.ticks_ms()

			await asyncio.sleep_ms(self.poll_ms)

	def get_current_state(self):
		return self.current_state

	def _action_for_state(self, state):
		if state == self.STATE_CONNECTED:
			return self.connected_action
		elif state == self.STATE_DISCONNECTED:
			return self.disconnected_action
		elif state == self.STATE_CONNECTING:
			return self.connecting_action
		elif state == self.STATE_NO_INTERNET:
			return self.no_internet_action
		return None

	def _transition_to(self, new_state):
		if new_state == self.current_state:
			return

		old_action = self._action_for_state(self.current_state)
		new_action = self._action_for_state(new_state)

		if self.debug:
			print(f"WiFi State: {self.current_state} -> {new_state}")
		self.current_state = new_state

		if old_action and old_action is not new_action:
			old_action.off()
		if new_action:
			new_action.on()

	async def _has_internet(self):
		writer = None
		try:
			_, writer = await asyncio.wait_for_ms(
				asyncio.open_connection(self.test_host, self.test_port),
				self.timeout_ms,
			)
			return True
		except Exception:
			return False
		finally:
			if writer is not None:
				try:
					writer.close()
					await writer.wait_closed()
				except Exception:
					pass


_clock_set = False


def sync_clock(host=None, tries=1):
	global _clock_set
	import ntptime
	if host:
		ntptime.host = host
	error = None
	for _ in range(max(1, tries)):
		try:
			ntptime.settime()
		except (OSError, OverflowError) as e:
			error = e
			continue
		_clock_set = True
		return True
	log.warning("Clock sync failed: %s", error)
	return False


def clock_is_set():
	return _clock_set
