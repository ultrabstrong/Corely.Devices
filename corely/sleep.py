import asyncio
import time

from corely.action import TaskAction

TIMER = 'timer'


class PinTrigger:
	def __init__(self, pin_number, falling=True, pull=None, rearm=None):
		from machine import Pin
		self._Pin = Pin
		if pull is None:
			pull = Pin.PULL_UP if falling else Pin.PULL_DOWN
		self.pin = Pin(pin_number, Pin.IN, pull)
		self.falling = falling
		self.rearm = rearm
		self.fired = False

	@property
	def active(self):
		return self.pin.value() == (0 if self.falling else 1)

	def arm(self, deep=False):
		self.fired = False
		edge = self._Pin.IRQ_FALLING if self.falling else self._Pin.IRQ_RISING
		try:
			import machine
			wake = machine.DEEPSLEEP if deep else machine.SLEEP
			self.pin.irq(handler=self._interrupt, trigger=edge, wake=wake)
		except (TypeError, AttributeError):
			self.pin.irq(handler=self._interrupt, trigger=edge)

	def disarm(self):
		self.pin.irq(handler=None)

	def _interrupt(self, pin):
		self.fired = True


class SleepCycle(TaskAction):
	POLL_MS = 50
	EARLY_MS = 5
	DEBOUNCE_MS = 80
	RELEASE_MS = 3000

	def __init__(self, awake_ms=5000, asleep_ms=15000, awake_action=None,
				 asleep_action=None, on_wake=None, on_sleep=None, sleep_fn=None,
				 debug=False):
		super().__init__()
		self.awake_ms = awake_ms
		self.asleep_ms = asleep_ms
		self.awake_action = awake_action
		self.asleep_action = asleep_action
		self.on_wake = on_wake
		self.on_sleep = on_sleep
		self.sleep_fn = sleep_fn
		self.debug = debug
		self.awake = False
		self.last_wake = None
		self.last_sleep = None
		self.cycles = 0
		self.false_wakes = 0
		self._triggers = []
		self._sleep_requested = False
		self._awake_since = time.ticks_ms()

	def wake_on(self, name, trigger):
		self._triggers.append((name, trigger, False))

	def toggle_on(self, name, trigger):
		self._triggers.append((name, trigger, True))

	def sleep_now(self):
		self._sleep_requested = True

	def keep_awake(self):
		self._awake_since = time.ticks_ms()

	@property
	def awake_remaining_ms(self):
		if not self.awake:
			return 0
		return max(0, self.awake_ms - time.ticks_diff(time.ticks_ms(), self._awake_since))

	def on(self):
		from corely.system import Watchdog
		limit = Watchdog.running_timeout_ms
		if limit is not None and (self.asleep_ms is None or self.asleep_ms >= limit):
			raise ValueError(
				"a {}ms watchdog would reset the board during a sleep".format(limit))
		super().on()

	async def run(self):
		if self.awake_action:
			self.awake_action.on()
		while True:
			self.awake = True
			self.keep_awake()
			self._sleep_requested = False
			reason = await self._awake_phase()

			self.awake = False
			self.last_sleep = reason
			if self.debug:
				print("SleepCycle: sleeping ({})".format(reason))
			if self.on_sleep:
				self.on_sleep(reason)
			self._switch(awake=False)
			await asyncio.sleep_ms(100)
			reason = self._sleep()
			self._switch(awake=True)

			self.cycles += 1
			self.last_wake = reason
			if self.debug:
				print("SleepCycle: woke ({})".format(reason))
			for name, trigger, _ in self._triggers:
				if name == reason and getattr(trigger, 'rearm', None):
					trigger.rearm()
			if self.on_wake:
				self.on_wake(reason)

	async def _awake_phase(self):
		toggles = [(n, t, True) for n, t, toggles in self._triggers if toggles]
		await self._settle(toggles)
		for _, trigger, _ in toggles:
			trigger.arm()
		try:
			while True:
				if self._sleep_requested:
					return 'requested'
				name = self._claimed(toggles)
				if name:
					return name
				if self.awake_remaining_ms <= 0:
					return TIMER
				await asyncio.sleep_ms(self.POLL_MS)
		finally:
			self._disarm()

	async def _settle(self, toggles):
		start = time.ticks_ms()
		while time.ticks_diff(time.ticks_ms(), start) < self.RELEASE_MS:
			held = False
			for name, trigger, _ in toggles:
				if trigger.active:
					confirm = getattr(trigger, 'confirm', None)
					if confirm is None:
						held = True
					elif confirm():
						self._sleep_requested = True
			if not held:
				break
			await asyncio.sleep_ms(self.POLL_MS)
		await asyncio.sleep_ms(self.DEBOUNCE_MS)

	def _claimed(self, triggers):
		for name, trigger, _ in triggers:
			if trigger.fired or trigger.active:
				trigger.fired = False
				confirm = getattr(trigger, 'confirm', None)
				if confirm is None or confirm():
					return name
		return None

	def cleanup(self):
		self.awake = False
		self._disarm()
		for action in (self.asleep_action, self.awake_action):
			if action:
				action.off()

	def _switch(self, awake):
		old, new = (self.asleep_action, self.awake_action) if awake else \
			(self.awake_action, self.asleep_action)
		if old:
			old.off()
		if new:
			new.on()

	def _sleep(self):
		sleep = self.sleep_fn
		if sleep is None:
			import machine
			sleep = machine.lightsleep

		for _, trigger, _ in self._triggers:
			trigger.arm()
		try:
			deadline = None
			if self.asleep_ms is not None:
				deadline = time.ticks_add(time.ticks_ms(), self.asleep_ms)
			while True:
				name = self._claimed(self._triggers)
				if name:
					return name
				if deadline is None:
					sleep()
				else:
					remaining = time.ticks_diff(deadline, time.ticks_ms())
					if remaining <= 0:
						return TIMER
					sleep(remaining)
				time.sleep_ms(1)
				if not any(t.fired or t.active for _, t, _ in self._triggers) and \
						(deadline is None or time.ticks_diff(deadline, time.ticks_ms()) > self.EARLY_MS):
					self.false_wakes += 1
		finally:
			self._disarm()

	def _disarm(self):
		for _, trigger, _ in self._triggers:
			try:
				trigger.disarm()
			except Exception:
				pass
