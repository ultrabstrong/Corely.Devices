import asyncio

from corely.sleep import PinTrigger

BELOW = 'below'
ABOVE = 'above'

WATCHING = 'watching'
RECOVERING = 'recovering'


class ThresholdAlarm:
	def __init__(self, sensor, pin_number, below=None, above=None, recover=None,
				 on_event=None, restore=None, falling=True, poll_ms=50):
		if below is None and above is None:
			raise ValueError("ThresholdAlarm needs below, above, or both")
		if recover is None:
			raise ValueError("ThresholdAlarm needs recover - a gap or a function")
		self.sensor = sensor
		self.below = below
		self.above = above
		self.recover = recover
		self.on_event = on_event
		self.poll_ms = poll_ms
		self.rearm = None
		self.events = 0
		self.last_event = None
		self._pin = PinTrigger(pin_number, falling=falling)
		self._limits = (None, None)
		self.state = None
		if restore:
			self._restore(restore)
		else:
			self._watch()

	@property
	def fired(self):
		return self._pin.fired

	@fired.setter
	def fired(self, value):
		self._pin.fired = value

	@property
	def active(self):
		return self._pin.active

	def arm(self, deep=False):
		self._pin.arm(deep=deep)

	def disarm(self):
		self._pin.disarm()

	def confirm(self):
		now = self.sensor.alarm_value()
		if self.state == WATCHING:
			direction = self._direction(now)
			self.events += 1
			self.last_event = direction
			self._recovery(direction)
			if self.on_event:
				self.on_event(direction)
			return True
		self._watch(now)
		return False

	async def run(self):
		self.arm()
		try:
			while True:
				if self.fired or self.active:
					self.fired = False
					self.confirm()
				await asyncio.sleep_ms(self.poll_ms)
		finally:
			self.disarm()

	def stop(self):
		self.disarm()
		self.sensor.disarm_alarm()

	def snapshot(self):
		return {
			'state': self.state,
			'limits': list(self._limits),
			'last_event': self.last_event,
			'events': self.events,
		}

	def _restore(self, snapshot):
		self._limits = tuple(snapshot['limits'])
		self.last_event = snapshot.get('last_event')
		self.events = snapshot.get('events', 0)
		if snapshot.get('state') == RECOVERING and self.last_event:
			self._recovery(self.last_event)
		else:
			low, high = self._limits
			self.sensor.arm_alarm(below=low, above=high)
			self.state = WATCHING

	def _watch(self, now=None):
		if now is None and (callable(self.below) or callable(self.above)):
			now = self.sensor.alarm_value()
		low = self.below(now) if callable(self.below) else self.below
		high = self.above(now) if callable(self.above) else self.above
		self._limits = (low, high)
		self.sensor.arm_alarm(below=low, above=high)
		self.state = WATCHING

	def _recovery(self, direction):
		low, high = self._limits
		crossed = low if direction == BELOW else high
		if callable(self.recover):
			back = self.recover(crossed)
		elif direction == BELOW:
			back = crossed + self.recover
		else:
			back = crossed - self.recover
		if direction == BELOW:
			self.sensor.arm_alarm(above=back)
		else:
			self.sensor.arm_alarm(below=back)
		self.state = RECOVERING

	def _direction(self, now):
		low, high = self._limits
		if low is not None and now < low:
			return BELOW
		if high is not None and now > high:
			return ABOVE
		if low is None:
			return ABOVE
		if high is None:
			return BELOW
		return BELOW if abs(now - low) <= abs(now - high) else ABOVE

	@property
	def latched(self):
		return self.sensor.alarm_latched()
