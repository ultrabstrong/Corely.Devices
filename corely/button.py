import asyncio
import time
from machine import Pin

AUTO_PULL = -1

_ON_DOWN = 'down'
_ON_RELEASE = 'release'
_AFTER_WINDOW = 'window'


class Button:
	def __init__(self, pin_number, on_press=None, on_release=None,
				 on_long_press=None, on_double_press=None,
				 long_press_ms=1000, double_press_ms=400, repeat_ms=None,
				 long_presses=None, debounce_ms=50, poll_ms=10,
				 active_low=True, pull=AUTO_PULL):
		holds = dict(long_presses or {})
		if on_long_press is not None:
			if long_press_ms in holds:
				raise ValueError(f"Two long presses at {long_press_ms}ms")
			holds[long_press_ms] = on_long_press
		self._long_presses = sorted(holds.items(), key=lambda hold: hold[0])

		if repeat_ms is not None and (self._long_presses or on_double_press):
			raise ValueError(
				"repeat_ms fires on_press while held, so it cannot be combined "
				"with a long press or on_double_press"
			)

		if pull == AUTO_PULL:
			pull = Pin.PULL_UP if active_low else Pin.PULL_DOWN
		self.button = Pin(pin_number, Pin.IN, pull)
		self._pressed_level = 0 if active_low else 1
		self.on_press = on_press
		self.on_release = on_release
		self.on_double_press = on_double_press
		self.double_press_ms = double_press_ms
		self.repeat_ms = repeat_ms
		self.debounce_ms = debounce_ms
		self.poll_ms = poll_ms

		if on_double_press is not None:
			self._press_at = _AFTER_WINDOW
		elif self._long_presses:
			self._press_at = _ON_RELEASE
		else:
			self._press_at = _ON_DOWN

	@property
	def is_pressed(self):
		return self.button.value() == self._pressed_level

	async def wait_for_press(self):
		await self._wait_until(False)
		await self._wait_until(True)

		await asyncio.sleep_ms(self.debounce_ms)

	async def run(self):
		await self._wait_until(False)

		while True:
			await self._wait_until(True)
			await asyncio.sleep_ms(self.debounce_ms)
			long_pressed = await self._hold()
			await self._released()

			if long_pressed:
				continue
			if self._press_at == _ON_RELEASE:
				self._call(self.on_press)
			elif self._press_at == _AFTER_WINDOW:
				await self._single_or_double()

	async def _hold(self):
		start = last_repeat = time.ticks_ms()
		if self._press_at == _ON_DOWN:
			self._call(self.on_press)

		reached = 0
		while self.is_pressed:
			now = time.ticks_ms()
			held_ms = time.ticks_diff(now, start)
			while (reached < len(self._long_presses)
					and held_ms >= self._long_presses[reached][0]):
				self._call(self._long_presses[reached][1])
				reached += 1
			if (self.repeat_ms is not None
					and time.ticks_diff(now, last_repeat) >= self.repeat_ms):
				last_repeat = now
				self._call(self.on_press)
			await asyncio.sleep_ms(self.poll_ms)
		return reached > 0

	async def _single_or_double(self):
		if not await self._pressed_within(self.double_press_ms):
			self._call(self.on_press)
			return

		await asyncio.sleep_ms(self.debounce_ms)
		self._call(self.on_double_press)
		await self._wait_until(False)
		await self._released()

	async def _released(self):
		await asyncio.sleep_ms(self.debounce_ms)
		self._call(self.on_release)

	async def _pressed_within(self, window_ms):
		start = time.ticks_ms()
		while time.ticks_diff(time.ticks_ms(), start) < window_ms:
			if self.is_pressed:
				return True
			await asyncio.sleep_ms(self.poll_ms)
		return False

	async def _wait_until(self, pressed):
		while self.is_pressed != pressed:
			await asyncio.sleep_ms(self.poll_ms)

	@staticmethod
	def _call(callback):
		if callback is not None:
			callback()
