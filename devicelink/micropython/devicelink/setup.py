import asyncio
import binascii
import hashlib
import json
import os
import time

from devicelink.request import authority

CHALLENGE_BYTES = 16
NEARBY_PASS_LONGEST_S = 600
LOCKED_OPS = ("hello", "nearby", "done", "cancel")
LOCKED_ERROR = "needs a nearby pass"
KEPT_FROM_PASS_ERROR = "this needs the button held on the device"
ENDING_ERROR = "setup mode is ending"

SETUP_IDLE_MS = 60 * 1000
SETUP_CONNECTED_IDLE_MS = 3 * 60 * 1000
SETUP_MAX_MS = 10 * 60 * 1000
IDLE_CHECK_MS = 1000
RX_MAX_BYTES = 512
LINE_PAUSE_MS = 1000
LOCKED_CONNECTION_MS = 30 * 1000
LINK_VERSION = 2
URL_HOST_REFUSED = ("?", "#", "@", "\\")
NETWORKS_SHOWN = 12
OPEN_SECURITY = 0
NOT_A_HOME_NETWORK = ("DIRECT-", "[")
SSID_MAX = 32
PASSWORD_MAX = 63


def strongest_networks(found, limit=NETWORKS_SHOWN):
	best = {}
	for entry in found:
		ssid, rssi, security = entry[0], entry[3], entry[4]
		try:
			name = ssid.decode()
		except UnicodeError:
			continue
		if not name or name.startswith(NOT_A_HOME_NETWORK):
			continue
		if name not in best or rssi > best[name]["rssi"]:
			best[name] = {"ssid": name, "rssi": rssi, "open": security == OPEN_SECURITY}
	return sorted(best.values(), key=lambda n: -n["rssi"])[:limit]


def _random(n):
	return os.urandom(n)


def nearby_message(mac, challenge, expires):
	return "nearby\n{}\n{}\n{}".format(mac, challenge, expires).encode()


def check_nearby_pass(given, public_key, mac, challenge, now, longest_s=NEARBY_PASS_LONGEST_S):
	if not public_key:
		raise ValueError("this device does not know its owner's key yet")
	if now is None:
		raise ValueError("this device does not know the time yet")
	expires = given.get("expires")
	if not isinstance(expires, int) or isinstance(expires, bool):
		raise ValueError("expires must be a whole number of seconds")
	if str(given.get("mac", "")).lower() != str(mac or "").lower():
		raise ValueError("the pass is for another device")
	if challenge is None or given.get("challenge") != challenge:
		raise ValueError("the pass is for another connection")
	if now > expires:
		raise ValueError("the pass has expired")
	if expires - now > longest_s:
		raise ValueError("the pass lasts longer than {} seconds".format(longest_s))
	try:
		signature = binascii.a2b_base64(given.get("signature") or "")
		key = binascii.a2b_base64(public_key)
	except (ValueError, TypeError):
		raise ValueError("the pass is not signed by the owner")
	from corely.signature import Ed25519SignatureProvider
	digest = hashlib.sha256(nearby_message(str(mac).lower(), challenge, expires)).digest()
	if len(signature) != 64 or len(key) != 32 or not Ed25519SignatureProvider().verify(digest, signature, key):
		raise ValueError("the pass is not signed by the owner")


CODES = {
	LOCKED_ERROR: "locked",
	KEPT_FROM_PASS_ERROR: "button_only",
	ENDING_ERROR: "ending",
	"unknown op": "unknown_op",
	"not a JSON object": "bad_message",
}


def reply(op, error=None, id=None, **fields):
	answer = {"op": op, "ok": error is None}
	if id is not None:
		answer["id"] = id
	if error is not None:
		answer["error"] = error
		if id is not None:
			answer["code"] = CODES.get(error, "refused")
	answer.update(fields)
	return json.dumps(answer) + "\n"


def request_id(message):
	given = message.get("id")
	if isinstance(given, int) and not isinstance(given, bool):
		return given
	return None


class SetupProtocol:
	def __init__(self, info, allowed_hosts, wifi_state=None, on_change=None, on_done=None, last_report=None,
			networks=None, connect=None, online=None, check_in=None, nearby_key=None, now=None, random=None,
			kept_from_pass=()):
		self.info = info
		self.nearby_key = nearby_key or (lambda: None)
		self.now = now or (lambda: None)
		self.random = random or _random
		self.locked = False
		self.challenge = None
		self.passed = False
		self.ending = False
		self.kept_from_pass = tuple(kept_from_pass)
		if isinstance(allowed_hosts, str):
			raise TypeError("allowed_hosts is a list of hosts, not one string")
		self.allowed_hosts = [h.lower() for h in allowed_hosts]
		self.wifi_state = wifi_state or (lambda: {"wifi": "no credentials", "ip": None})
		self.on_change = on_change
		self.on_done = on_done
		self.last_report = last_report or (lambda: None)
		self.networks = networks or (lambda: [])
		self.connect = connect
		self.online = online or (lambda: None)
		self.check_in = check_in
		self.staged = {}
		self.cancelled = False
		self._last = None

	def new_connection(self):
		self._last = None

	def is_paired(self):
		return False

	def settings_id(self):
		return None

	def save(self, staged):
		pass

	def commit(self):
		if self.staged:
			self.save(self.staged)
		self.staged = {}

	def discard(self):
		self.staged = {}

	def handle(self, line):
		try:
			message = json.loads(line)
			if not isinstance(message, dict):
				raise ValueError
		except ValueError:
			return reply(None, error="not a JSON object")
		op = message.get("op")
		id = request_id(message)
		last = self._last
		if id is not None and last is not None and last[0] == id and last[1] == op:
			return last[2]
		answer = self._answer(op, id, message)
		if id is not None:
			self._last = (id, op, answer)
		return answer

	def _answer(self, op, id, message):
		if self.ending:
			return reply(op, error=ENDING_ERROR, id=id)
		handler = getattr(self, "_op_" + str(op), None)
		if handler is None:
			return reply(op, error="unknown op", id=id)
		if self.locked and op not in LOCKED_OPS:
			return reply(op, error=LOCKED_ERROR, id=id)
		if self.passed and op in self.kept_from_pass:
			return reply(op, error=KEPT_FROM_PASS_ERROR, id=id)
		try:
			return reply(op, id=id, **(handler(message) or {}))
		except ValueError as e:
			return reply(op, error=str(e), id=id)

	def _op_hello(self, message):
		answer = dict(self.info)
		answer["paired"] = bool(self.is_paired())
		answer["settings_id"] = self.settings_id()
		if request_id(message) is not None:
			answer["link"] = LINK_VERSION
		if self.locked:
			self.challenge = binascii.hexlify(self.random(CHALLENGE_BYTES)).decode()
			answer["challenge"] = self.challenge
		return answer

	def _op_nearby(self, message):
		given = message.get("pass")
		if not isinstance(given, dict):
			raise ValueError("pass must be an object")
		check_nearby_pass(given, self.nearby_key(), self.info.get("mac"), self.challenge, self.now())
		self.challenge = None
		self.locked = False
		self.passed = True

	def _op_networks(self, message):
		return {"networks": self.networks()}

	def _op_wifi(self, message):
		ssid = message.get("ssid")
		password = message.get("password")
		if not isinstance(ssid, str) or not ssid or len(ssid) > SSID_MAX:
			raise ValueError("ssid must be 1 to {} characters".format(SSID_MAX))
		if not isinstance(password, str) or len(password) > PASSWORD_MAX:
			raise ValueError("password must be up to {} characters".format(PASSWORD_MAX))
		self.staged["wifi"] = {"ssid": ssid, "password": password}
		self.changed("wifi")

	def _op_device_url(self, message):
		url = message.get("url")
		if not isinstance(url, str) or not url.startswith("https://"):
			raise ValueError("url must start with https://")
		host = authority(url)
		if not self.allowed_hosts:
			raise ValueError("this device takes no API address")
		if host not in self.allowed_hosts:
			raise ValueError("url must be on " + ", ".join(self.allowed_hosts) + ", not " + host)
		if any(c in url.split("/", 3)[2] for c in URL_HOST_REFUSED):
			raise ValueError("url host must not hold ?, #, @ or \\")
		if not url.endswith("/"):
			url += "/"
		self.staged["device_url"] = url
		self.changed("device_url")

	def _op_connect(self, message):
		if self.connect is None:
			raise ValueError("this device cannot go online during pairing")
		self.connect()
		return {"online": self.online()}

	def _op_status(self, message):
		answer = dict(self.wifi_state())
		answer["paired"] = bool(self.is_paired())
		answer["settings_id"] = self.settings_id()
		answer["last_report"] = self.last_report()
		answer["online"] = self.online()
		return answer

	def _op_check_in(self, message):
		if self.check_in is None:
			raise ValueError("this device cannot check in during pairing")
		return {"started": self.check_in()}

	def _op_cancel(self, message):
		self.discard()
		self.cancelled = True
		if self.on_done:
			self.on_done()

	def _op_done(self, message):
		if self.on_done:
			self.on_done()

	def changed(self, what):
		if self.on_change:
			self.on_change(what)


class _ConnectionWatch:
	def __init__(self, action, ended, started=None):
		self.action = action
		self.ended = ended
		self.started = started

	def on(self):
		if self.started:
			self.started()
		if self.action:
			self.action.on()

	def off(self):
		if self.action:
			self.action.off()
		self.ended()


class SetupMode:
	def __init__(self, name, protocol, advertising_action=None, connected_action=None, peripheral=None,
			on_stuck=None, locked_connection_ms=LOCKED_CONNECTION_MS):
		self.name = name
		self.on_stuck = on_stuck
		self.locked_connection_ms = locked_connection_ms
		self._connected_at = None
		self.protocol = protocol
		self.advertising_action = advertising_action
		self.connected_action = connected_action
		self.peripheral = peripheral
		self._finished = None
		self._heard = 0
		self._locked_run = False

	async def run(self, idle_ms=SETUP_IDLE_MS, max_ms=SETUP_MAX_MS, connected_idle_ms=SETUP_CONNECTED_IDLE_MS,
			locked=False):
		self._finished = asyncio.Event()
		self.protocol.locked = locked
		self.protocol.challenge = None
		self.protocol.passed = False
		self.protocol.ending = False
		previous_done = self.protocol.on_done

		def done():
			if previous_done:
				previous_done()
			self._finished.set()

		self.protocol.on_done = done
		self._locked_run = locked
		if self.peripheral is None:
			from corely.ble_peripheral import BleUartPeripheral
			self.peripheral = BleUartPeripheral(
				self.name, on_line=self.line, rx_size=RX_MAX_BYTES, line_pause_ms=LINE_PAUSE_MS,
				advertising_action=self.advertising_action, on_stuck=self.on_stuck,
				connected_action=_ConnectionWatch(self.connected_action, self.connection_ended, self.connection_started))
		task = asyncio.create_task(self.peripheral.run())
		started = self._heard = time.ticks_ms()
		finished = False
		try:
			while True:
				now = time.ticks_ms()
				idle = time.ticks_diff(now, self._heard)
				limit = max(idle_ms, connected_idle_ms) if self.peripheral.is_connected else idle_ms
				left = max_ms - time.ticks_diff(now, started)
				if idle >= limit or left <= 0:
					break
				self._drop_a_locked_connection(now)
				try:
					await asyncio.wait_for_ms(self._finished.wait(), min(limit - idle, left, IDLE_CHECK_MS))
					finished = True
					break
				except asyncio.TimeoutError:
					pass
		finally:
			self.protocol.ending = True
			dropped = False
			try:
				await asyncio.sleep_ms(300)
				self.peripheral.disconnect()
				dropped = True
				await asyncio.sleep_ms(200)
			finally:
				if not dropped:
					self.peripheral.disconnect()
				task.cancel()
				self._locked_run = False
				self.protocol.on_done = previous_done
				self.protocol.locked = False
				self.protocol.challenge = None
				self.protocol.passed = False
				self.protocol.ending = False
				for action in (self.advertising_action, self.connected_action):
					if action:
						action.off()
		return finished

	def connection_started(self):
		self._connected_at = time.ticks_ms()
		self.protocol.new_connection()

	def _drop_a_locked_connection(self, now):
		started = self._connected_at
		if started is None or not self._locked_run or not self.protocol.locked or not self.peripheral.is_connected:
			return
		if time.ticks_diff(now, started) >= self.locked_connection_ms:
			self._connected_at = None
			self.peripheral.disconnect()

	def connection_ended(self):
		self._connected_at = None
		self.protocol.new_connection()
		if self._locked_run:
			self.protocol.locked = True
			self.protocol.challenge = None
			self.protocol.passed = False
			self.protocol.discard()

	def line(self, line):
		self._heard = time.ticks_ms()
		self.peripheral.send(self.protocol.handle(line))
