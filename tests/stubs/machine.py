PWRON_RESET = 1
WDT_RESET = 3

next_reset_cause = PWRON_RESET
resets = []


def reset_cause():
	return next_reset_cause


def reset():
	resets.append(True)


SLEEP = 'SLEEP'
DEEPSLEEP = 'DEEPSLEEP'
deep_sleeps = []


def deepsleep(ms=None):
	deep_sleeps.append(ms)


class WDT:
	def __init__(self, timeout=5000):
		self.timeout = timeout
		self.feeds = 0

	def feed(self):
		self.feeds += 1


class Pin:
	OUT = 'OUT'
	IN = 'IN'
	OPEN_DRAIN = 'OPEN_DRAIN'
	IRQ_FALLING = 'IRQ_FALLING'
	IRQ_RISING = 'IRQ_RISING'

	def irq(self, handler=None, trigger=None):
		self.irq_handler = handler
		self.irq_trigger = trigger

	def fire_irq(self):
		if getattr(self, 'irq_handler', None):
			self.irq_handler(self)
	PULL_UP = 'PULL_UP'
	PULL_DOWN = 'PULL_DOWN'

	def __init__(self, id, mode=None, pull=None):
		self.id = id
		self.mode = mode
		self.pull = pull
		self.writes = []
		self._rest = 1 if pull == Pin.PULL_UP else 0
		self._value = self._rest

	def value(self, val=None):
		if val is None:
			return self._value
		self._value = val
		self.writes.append(val)
		return None

	def press(self):
		self._value = 1 - self._rest

	def release(self):
		self._value = self._rest


class PWM:
	def __init__(self, pin, freq=None, duty_u16=0):
		self.pin = pin
		self._freq = freq
		self._duty = duty_u16
		self.duties = []

	def freq(self, value=None):
		if value is None:
			return self._freq
		self._freq = value
		return None

	def duty_u16(self, value=None):
		if value is None:
			return self._duty
		self._duty = value
		self.duties.append(value)
		return None

	def deinit(self):
		self._duty = 0
