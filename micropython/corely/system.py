import asyncio
import gc
import os
import time

import machine


def _read(path, default=""):
	try:
		with open(path) as f:
			return f.read().strip()
	except OSError:
		return default


def _write(path, text):
	with open(path, "w") as f:
		f.write(text)


def _remove(path):
	try:
		os.remove(path)
	except OSError:
		pass


class Watchdog:
	running_timeout_ms = None

	def __init__(self, timeout_ms=8000, feed_ms=None):
		self.timeout_ms = timeout_ms
		self.feed_ms = feed_ms or timeout_ms // 4
		self._wdt = machine.WDT(timeout=timeout_ms)
		Watchdog.running_timeout_ms = timeout_ms

	async def run(self):
		while True:
			self._wdt.feed()
			await asyncio.sleep_ms(self.feed_ms)


class BootGuard:
	def __init__(self, path, limit=3, stable_ms=60000):
		self.path = path
		self.limit = limit
		self.stable_ms = stable_ms
		try:
			self.count = int(_read(path, "0") or 0) + 1
		except ValueError:
			self.count = 1
		_write(path, str(self.count))
		self.tripped = self.count > limit
		self.stable = False

	async def run(self):
		await asyncio.sleep_ms(self.stable_ms)
		self.mark_stable()

	def mark_stable(self):
		_write(self.path, "0")
		self.stable = True


POWER_ON = 'power-on'
WATCHDOG = 'watchdog'
DEEP_SLEEP = 'deep-sleep'
OTHER = 'other'


def last_reset(marker_path):
	reason = _read(marker_path)
	if reason:
		_remove(marker_path)
		return reason

	cause = machine.reset_cause()
	if cause == getattr(machine, "PWRON_RESET", None):
		return POWER_ON
	if cause == getattr(machine, "WDT_RESET", None):
		return WATCHDOG
	if cause == getattr(machine, "DEEPSLEEP_RESET", None):
		return DEEP_SLEEP
	return OTHER


def reset(reason, marker_path):
	_write(marker_path, reason)
	machine.reset()


def deep_sleep(ms, marker_path, wake=(), guard=None):
	if Watchdog.running_timeout_ms is not None:
		raise ValueError("the watchdog would reset the board during a deep sleep")
	if guard:
		guard.mark_stable()
	for trigger in wake:
		trigger.arm(deep=True)
	_write(marker_path, DEEP_SLEEP)
	machine.deepsleep(ms)


def wake_reason(alarms=None, pins=None):
	for name, sensor in (alarms or {}).items():
		try:
			if sensor.alarm_latched():
				return name
		except OSError:
			pass
	for name, trigger in (pins or {}).items():
		if trigger.active:
			return name
	return 'timer'


def log_task_errors(logger):
	from corely.logs import format_exception

	def handler(loop, context):
		error = context.get("exception")
		if error is None:
			logger.error("Task failed: %s", context.get("message"))
		else:
			logger.error("Task failed:\n%s", format_exception(error))

	asyncio.get_event_loop().set_exception_handler(handler)


def memory():
	gc.collect()
	return {'free': gc.mem_free(), 'used': gc.mem_alloc()}


def storage(path="/"):
	block, fragment, blocks, free = os.statvfs(path)[:4]
	size = fragment or block
	return {'total': blocks * size, 'free': free * size}


def firmware():
	info = os.uname()
	return info.release, info.machine


class SystemMonitor:
	def __init__(self, interval_ms=100, memory_every_ms=10000):
		self.interval_ms = interval_ms
		self.memory_every_ms = memory_every_ms
		self.uptime_ms = time.ticks_ms()
		self.max_lag_ms = 0
		self.avg_lag_ms = 0.0
		self.collections = 0
		self.mem_low = None
		self.sample_memory()

	@property
	def uptime_s(self):
		return self.uptime_ms / 1000

	def reset_max(self):
		self.max_lag_ms = 0

	def sample_memory(self):
		gc.collect()
		self.collections += 1
		self.mem_free = gc.mem_free()
		self.mem_low = self.mem_free if self.mem_low is None else min(self.mem_low, self.mem_free)

	async def run(self):
		since_memory = 0
		while True:
			start = time.ticks_ms()
			await asyncio.sleep_ms(self.interval_ms)
			elapsed = time.ticks_diff(time.ticks_ms(), start)
			self.uptime_ms += elapsed
			lag = max(0, elapsed - self.interval_ms)
			self.max_lag_ms = max(self.max_lag_ms, lag)
			self.avg_lag_ms += (lag - self.avg_lag_ms) * 0.05
			since_memory += elapsed
			if since_memory >= self.memory_every_ms:
				since_memory = 0
				self.sample_memory()
