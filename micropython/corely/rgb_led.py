import asyncio
from machine import Pin, PWM

from corely.action import Action, TaskAction
from corely.led import sine_wave, square_wave, start_step

BLACK = (0, 0, 0)
RED = (255, 0, 0)
GREEN = (0, 255, 0)
BLUE = (0, 0, 255)
YELLOW = (255, 255, 0)
CYAN = (0, 255, 255)
MAGENTA = (255, 0, 255)
WHITE = (255, 255, 255)
ORANGE = (255, 60, 0)
PURPLE = (140, 0, 255)
PINK = (255, 50, 90)
TEAL = (0, 255, 120)

COLOURS = {
	'black': BLACK,
	'off': BLACK,
	'red': RED,
	'green': GREEN,
	'blue': BLUE,
	'yellow': YELLOW,
	'cyan': CYAN,
	'magenta': MAGENTA,
	'white': WHITE,
	'orange': ORANGE,
	'purple': PURPLE,
	'pink': PINK,
	'teal': TEAL,
}

_MODE_SOLID = 'solid'
_MODE_BLINK = 'blink'
_MODE_PULSE = 'pulse'
_MODE_RAINBOW = 'rainbow'


def resolve_colour(colour):
	if isinstance(colour, str):
		try:
			return COLOURS[colour.lower()]
		except KeyError:
			raise ValueError(f"Unknown colour '{colour}'")

	if len(colour) != 3:
		raise ValueError("A colour needs three channels: (red, green, blue)")
	return tuple(colour)


def hue_to_colour(hue):
	hue = hue % 360
	sector, offset = divmod(hue, 60)
	rising = int(offset * 255 / 60)
	falling = 255 - rising

	if sector == 0:
		return (255, rising, 0)
	if sector == 1:
		return (falling, 255, 0)
	if sector == 2:
		return (0, 255, rising)
	if sector == 3:
		return (0, falling, 255)
	if sector == 4:
		return (rising, 0, 255)
	return (255, 0, falling)


class RgbLed(TaskAction):
	DEFAULT_BLINK_MS = 500
	DEFAULT_PULSE_MS = 2000
	PULSE_STEPS = 50
	DEFAULT_RAINBOW_MS = 1000
	RAINBOW_STEPS = 60
	PWM_FREQ = 1000

	DEFAULT_CHANNEL_SCALE = (1.0, 0.20, 0.5)

	def __init__(self, red_pin, green_pin, blue_pin, colour=WHITE,
				 brightness=1.0, active_high=True, channel_scale=None,
				 debug=False):
		super().__init__()
		self._channels = tuple(
			PWM(Pin(pin)) for pin in (red_pin, green_pin, blue_pin)
		)
		for channel in self._channels:
			channel.freq(self.PWM_FREQ)

		self.pins = (red_pin, green_pin, blue_pin)
		self.colour = resolve_colour(colour)
		self.brightness = brightness
		self.active_high = active_high
		self.channel_scale = channel_scale or self.DEFAULT_CHANNEL_SCALE
		self.debug = debug

		self.blink_interval_ms = self.DEFAULT_BLINK_MS
		self.pulse_ms = self.DEFAULT_PULSE_MS
		self.pulse_start_degrees = 0
		self.pulse_shape = sine_wave
		self.rainbow_cycle_ms = self.DEFAULT_RAINBOW_MS
		self._mode = _MODE_SOLID
		self._active = False

		self._write(BLACK)

	@property
	def is_on(self):
		return self._active

	@property
	def mode(self):
		return self._mode

	def on(self):
		self._active = True
		if self._mode == _MODE_SOLID:
			self._write(self.colour)
		else:
			super().on()
		if self.debug:
			print(f"RGB on pins {self.pins}: {self._mode} {self.colour}")

	def off(self):
		self._active = False
		super().off()
		if self.debug:
			print(f"RGB on pins {self.pins} OFF")

	def solid(self, colour=None):
		if colour is not None:
			self.colour = resolve_colour(colour)
		self._switch_mode(_MODE_SOLID)

	def blink(self, interval_ms=None, colour=None):
		if interval_ms is not None:
			self.blink_interval_ms = interval_ms
		if colour is not None:
			self.colour = resolve_colour(colour)
		self._switch_mode(_MODE_BLINK)

	def pulse(self, period_ms=None, colour=None, start_degrees=None, shape=None):
		if period_ms is not None:
			self.pulse_ms = period_ms
		if colour is not None:
			self.colour = resolve_colour(colour)
		if start_degrees is not None:
			self.pulse_start_degrees = start_degrees
		if shape is not None:
			self.pulse_shape = shape
		self._switch_mode(_MODE_PULSE)

	def rainbow(self, cycle_ms=None):
		if cycle_ms is not None:
			self.rainbow_cycle_ms = cycle_ms
		self._switch_mode(_MODE_RAINBOW)

	def steady(self, colour):
		return _RgbMode(self, _MODE_SOLID, colour=colour)

	def blinking(self, colour, interval_ms=None):
		return _RgbMode(self, _MODE_BLINK, colour=colour, interval_ms=interval_ms)

	def cycling(self, cycle_ms=None):
		return _RgbMode(self, _MODE_RAINBOW, cycle_ms=cycle_ms)

	def pulsing(self, colour, period_ms=None, start_degrees=0, shape=sine_wave):
		return _RgbMode(self, _MODE_PULSE, colour=colour, interval_ms=period_ms, start_degrees=start_degrees,
			shape=shape)

	async def run(self):
		if self._mode == _MODE_BLINK:
			await self._wave_loop(square_wave, 2, 2 * self.blink_interval_ms)
		elif self._mode == _MODE_PULSE:
			await self._wave_loop(self.pulse_shape, self.PULSE_STEPS, self.pulse_ms,
				start_step(self.pulse_start_degrees, self.PULSE_STEPS))
		else:
			await self._rainbow_loop()

	def cleanup(self):
		self._write(BLACK)

	async def _wave_loop(self, shape, steps, period_ms, step=0):
		step_ms = max(1, period_ms // steps)
		while True:
			self._write(self.colour, shape(step / steps))
			step = (step + 1) % steps
			await asyncio.sleep_ms(step_ms)

	async def _rainbow_loop(self):
		step_ms = max(1, self.rainbow_cycle_ms // self.RAINBOW_STEPS)
		step_degrees = 360 // self.RAINBOW_STEPS
		hue = 0
		while True:
			self._write(hue_to_colour(hue))
			hue = (hue + step_degrees) % 360
			await asyncio.sleep_ms(step_ms)

	def _switch_mode(self, mode):
		was_on = self._active
		if was_on:
			super().off()

		self._mode = mode

		if was_on:
			self._active = True
			if mode == _MODE_SOLID:
				self._write(self.colour)
			else:
				super().on()

	def _write(self, colour, fraction=1.0):
		for channel, value, scale in zip(self._channels, colour, self.channel_scale):
			level = int(value * scale * self.brightness * fraction * 257)
			level = min(65535, max(0, level))
			channel.duty_u16(level if self.active_high else 65535 - level)


class _RgbMode(Action):
	def __init__(self, rgb, mode, colour=None, interval_ms=None, cycle_ms=None, start_degrees=0, shape=sine_wave):
		self.rgb = rgb
		self.mode = mode
		self.colour = resolve_colour(colour) if colour is not None else None
		self.interval_ms = interval_ms
		self.cycle_ms = cycle_ms
		self.start_degrees = start_degrees
		self.shape = shape

	def on(self):
		if self.mode == _MODE_SOLID:
			self.rgb.solid(self.colour)
		elif self.mode == _MODE_BLINK:
			self.rgb.blink(interval_ms=self.interval_ms, colour=self.colour)
		elif self.mode == _MODE_PULSE:
			self.rgb.pulse(period_ms=self.interval_ms, colour=self.colour, start_degrees=self.start_degrees,
				shape=self.shape)
		else:
			self.rgb.rainbow(cycle_ms=self.cycle_ms)
		self.rgb.on()

	def off(self):
		self.rgb.off()
