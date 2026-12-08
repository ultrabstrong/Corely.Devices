import asyncio
from math import cos, pi, tan
from machine import Pin, PWM

from corely.action import Action, TaskAction

_SOLID = 'solid'
_BLINK = 'blink'
_PULSE = 'pulse'


def square_wave(fraction):
	return 1.0 if fraction < 0.5 else 0.0


def start_step(start_degrees, steps):
	return round((start_degrees % 360) * steps / 360) % steps


def sine_wave(fraction):
	return (1 - cos(2 * pi * fraction)) / 2


RAMP_STEEPNESS = 1.3
HEARTBEAT_RISE = 0.15


def ramp_wave(fraction):
	return tan(fraction * RAMP_STEEPNESS) / tan(RAMP_STEEPNESS)


def heartbeat_wave(fraction):
	if fraction < HEARTBEAT_RISE:
		return fraction / HEARTBEAT_RISE
	return ((1 - fraction) / (1 - HEARTBEAT_RISE)) ** 2


class Led(TaskAction):
	DEFAULT_BLINK_MS = 500
	DEFAULT_PULSE_MS = 2000
	PULSE_STEPS = 50
	PWM_FREQ = 1000

	def __init__(self, pin_number, blink_interval_ms=None, brightness=1.0,
				 debug=False, active_high=True):
		super().__init__()
		self.pin_number = pin_number
		self.active_high = active_high
		self.pin = Pin(pin_number, Pin.OUT)
		self.led = self.pin
		self.blink_interval_ms = blink_interval_ms
		self.pulse_ms = self.DEFAULT_PULSE_MS
		self.pulse_start_degrees = 0
		self.pulse_shape = sine_wave
		self.debug = debug
		self._mode = _BLINK if blink_interval_ms is not None else _SOLID
		self._active = False
		self._pwm = None
		self._brightness = 1.0

		self._write_level(0.0)

		if brightness != 1.0:
			self.set_brightness(brightness)

	@property
	def is_on(self):
		return self._active

	@property
	def is_blinking(self):
		return self._mode == _BLINK

	@property
	def is_pulsing(self):
		return self._mode == _PULSE

	@property
	def brightness(self):
		return self._brightness

	def set_brightness(self, brightness):
		if not 0.0 <= brightness <= 1.0:
			raise ValueError("brightness must be between 0.0 and 1.0")

		self._brightness = brightness
		if brightness < 1.0:
			self._ensure_pwm()

		if self._active and self._mode == _SOLID:
			self._write_level(1.0)

	def on(self):
		self._active = True
		if self._mode == _SOLID:
			self._write_level(1.0)
		else:
			super().on()
		if self.debug:
			print(f"LED on pin {self.pin_number} {self._describe()}")

	def off(self):
		self._active = False
		super().off()
		if self.debug:
			print(f"LED on pin {self.pin_number} OFF")

	def solid(self):
		self._switch_mode(_SOLID)

	def blink(self, interval_ms=None):
		if interval_ms is not None:
			self.blink_interval_ms = interval_ms
		elif self.blink_interval_ms is None:
			self.blink_interval_ms = self.DEFAULT_BLINK_MS
		self._switch_mode(_BLINK)

	def pulse(self, period_ms=None, start_degrees=None, shape=None):
		if period_ms is not None:
			self.pulse_ms = period_ms
		if start_degrees is not None:
			self.pulse_start_degrees = start_degrees
		if shape is not None:
			self.pulse_shape = shape
		self._ensure_pwm()
		self._switch_mode(_PULSE)

	def blinking(self, interval_ms=None):
		return _LedMode(self, _BLINK, interval_ms or self.blink_interval_ms or self.DEFAULT_BLINK_MS)

	def steady(self):
		return _LedMode(self, _SOLID)

	def pulsing(self, period_ms=None, start_degrees=0, shape=sine_wave):
		return _LedMode(self, _PULSE, period_ms or self.pulse_ms, start_degrees, shape)

	async def run(self):
		step = 0
		if self._mode == _PULSE:
			shape, steps, period_ms = self.pulse_shape, self.PULSE_STEPS, self.pulse_ms
			step = start_step(self.pulse_start_degrees, steps)
		else:
			shape, steps, period_ms = square_wave, 2, 2 * self.blink_interval_ms

		step_ms = max(1, period_ms // steps)
		while True:
			self._write_level(shape(step / steps))
			step = (step + 1) % steps
			await asyncio.sleep_ms(step_ms)

	def cleanup(self):
		self._write_level(0.0)

	def _switch_mode(self, mode):
		self._mode = mode
		if self._active:
			super().off()
			if mode == _SOLID:
				self._write_level(1.0)
			else:
				super().on()

	def _ensure_pwm(self):
		if self._pwm is None:
			self._pwm = PWM(self.pin)
			self._pwm.freq(self.PWM_FREQ)

	def _write_level(self, fraction):
		if self._pwm is None:
			lit = fraction >= 0.5
			self.pin.value(1 if lit == self.active_high else 0)
		else:
			duty = int(65535 * fraction * self._brightness)
			self._pwm.duty_u16(duty if self.active_high else 65535 - duty)

	def _describe(self):
		if self._mode == _BLINK:
			return f"BLINKING at {self.blink_interval_ms}ms"
		if self._mode == _PULSE:
			return f"PULSING every {self.pulse_ms}ms"
		return "ON"


class _LedMode(Action):
	def __init__(self, led, mode, interval_ms=None, start_degrees=0, shape=sine_wave):
		self.led = led
		self.mode = mode
		self.interval_ms = interval_ms
		self.start_degrees = start_degrees
		self.shape = shape

	@property
	def blink_interval_ms(self):
		return self.interval_ms if self.mode == _BLINK else None

	def on(self):
		if self.mode == _SOLID:
			self.led.solid()
		elif self.mode == _BLINK:
			self.led.blink(self.interval_ms)
		else:
			self.led.pulse(self.interval_ms, self.start_degrees, self.shape)
		self.led.on()

	def off(self):
		self.led.off()
