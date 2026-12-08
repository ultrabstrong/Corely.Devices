import asyncio
import logging
import time

log = logging.getLogger("corely.sensors")


class SensorError(Exception):
	pass


class Sensor:
	name = "sensor"
	errors = (OSError, RuntimeError, SensorError)
	stuck_after = None
	steady_after = 30

	def __init__(self, debug=False):
		self.debug = debug
		self.latest = {}
		self.error = None
		self.failures = 0
		self.consecutive_failures = 0
		self.reopens = 0
		self._last = None
		self._repeats = 0
		self._incident = 0
		self._good = 0

	def open(self):
		pass

	async def read(self):
		raise NotImplementedError("Subclasses must implement read()")

	def validate(self, readings):
		pass

	def reopen(self):
		self.open()
		self.reopens += 1
		self._last = None
		self._repeats = 0

	async def update(self):
		try:
			readings = await self.read()
			if readings:
				self.validate(readings)
				self._check_stuck(readings)
		except self.errors as e:
			self.latest = {}
			self.error = e
			self.failures += 1
			self.consecutive_failures += 1
			reason = str(e) or type(e).__name__
			if not self._incident:
				log.warning("%s read failed: %s", self.name, reason)
			self._incident += 1
			self._good = 0
			if self.debug:
				print(f"{self.name}: read failed: {reason}")
			return self.latest

		self.consecutive_failures = 0
		if self._incident:
			self._good += 1
			if self._good >= self.steady_after:
				log.warning("%s steady again after %d failed reads", self.name, self._incident)
				self._incident = 0
				self._good = 0
		self.latest = readings
		self.error = None
		return readings

	def _check_stuck(self, readings):
		if self.stuck_after is None:
			return
		self._repeats = self._repeats + 1 if readings == self._last else 0
		self._last = readings
		if self._repeats >= self.stuck_after:
			raise SensorError(f"same reading {self._repeats + 1} times running")


class Bme280(Sensor):
	name = "BME280"
	stuck_after = 60

	def __init__(self, i2c, address=0x76, debug=False):
		super().__init__(debug)
		self.i2c = i2c
		self.address = address
		self.open()

	def open(self):
		self._chip = _continuous_bme280(self.i2c, self.address)

	async def read(self):
		temperature, pressure, humidity = self._chip.read_compensated_data()
		if not self._chip.fresh:
			return {}
		return {
			'temperature': temperature,
			'humidity': humidity,
			'pressure': pressure / 100,
		}

	def validate(self, readings):
		clamped = (
			readings['temperature'] in (-40, 85)
			or readings['humidity'] in (0, 100)
			or readings['pressure'] in (300, 1100)
		)
		if clamped:
			raise SensorError(f"reading on a driver clamp: {readings}")


class Tsl2591(Sensor):
	name = "TSL2591"

	MAX_LUX = 6000

	ADDRESS = 0x29

	_COMMAND = 0xA0
	_ENABLE = 0x00
	_THRESHOLDS = 0x04
	_NP_THRESHOLDS = 0x08
	_PERSIST = 0x0C
	_STATUS = 0x13
	_ALS_INTERRUPT_FLAG = 0x10
	_NO_LIMIT = 60000
	_CLEAR_INTERRUPT = 0xE7
	_POWER_ONLY = 0x01
	_POWER_AND_ALS = 0x03
	_ALS_INTERRUPT = 0x10

	_GAINS = {0x00: 1, 0x10: 25, 0x20: 428, 0x30: 9876}
	_LUX_DF = 408.0

	def __init__(self, i2c, debug=False):
		super().__init__(debug)
		self.i2c = i2c
		self._interrupt = None
		self.open()

	def open(self):
		from tsl2591 import TSL2591
		self._chip = TSL2591(self.i2c)
		self._write(self._ENABLE, self._POWER_AND_ALS)
		if self._interrupt:
			self.set_light_interrupt(*self._interrupt)

	def raw_full_spectrum(self):
		return self._chip.raw_luminosity[0]

	def alarm_value(self):
		return self.raw_full_spectrum()

	def arm_alarm(self, below=None, above=None):
		self.set_light_interrupt(below_counts=below, above_counts=above)

	def clear_alarm(self):
		self.clear_interrupt()

	def disarm_alarm(self):
		self.disable_interrupt()

	def alarm_latched(self):
		status = self.i2c.readfrom_mem(self.ADDRESS, self._COMMAND | self._STATUS, 1)[0]
		return bool(status & self._ALS_INTERRUPT_FLAG)

	def set_light_interrupt(self, below_lux=None, above_lux=None, persist=3,
							below_counts=None, above_counts=None):
		low = 0
		if below_counts is not None:
			low = below_counts
		elif below_lux is not None:
			low = self.lux_to_counts(below_lux)
		high = self._NO_LIMIT
		if above_counts is not None:
			high = above_counts
		elif above_lux is not None:
			high = self.lux_to_counts(above_lux)
		low = max(0, min(self._NO_LIMIT, int(low)))
		high = max(0, min(self._NO_LIMIT, int(high)))
		self._interrupt = (below_lux, above_lux, persist, below_counts, above_counts)

		self._write(self._ENABLE, self._POWER_ONLY)
		limits = (low & 0xFF, low >> 8, high & 0xFF, high >> 8)
		for base in (self._THRESHOLDS, self._NP_THRESHOLDS):
			for offset, byte in enumerate(limits):
				self._write(base + offset, byte)
		self._write(self._PERSIST, persist)
		self.clear_interrupt()
		self._write(self._ENABLE, self._POWER_AND_ALS | self._ALS_INTERRUPT)

	def clear_interrupt(self):
		self.i2c.writeto(self.ADDRESS, bytes([self._CLEAR_INTERRUPT]))

	def disable_interrupt(self):
		self._interrupt = None
		self._write(self._ENABLE, self._POWER_AND_ALS)
		self.clear_interrupt()

	def lux_to_counts(self, lux):
		gain = self._GAINS.get(getattr(self._chip, "_gain", 0x10), 25)
		atime = 100 * (getattr(self._chip, "_integration", 0) + 1)
		counts_per_lux = atime * gain / self._LUX_DF
		return max(0, min(self._NO_LIMIT, int(lux * counts_per_lux)))

	def _write(self, register, value):
		self.i2c.writeto(self.ADDRESS, bytes([self._COMMAND | register, value]))

	async def read(self):
		full, ir = self._chip.raw_luminosity
		try:
			lux = max(0.0, self._chip.lux)
		except RuntimeError:
			lux = self.MAX_LUX
		return {'lux': lux, 'light_full': full, 'light_ir': ir}

	def validate(self, readings):
		if readings['light_ir'] > readings['light_full']:
			raise SensorError(f"infrared above full spectrum: {readings}")

	def disable(self):
		self._chip.disable()


class Sgp40(Sensor):
	name = "SGP40"
	stuck_after = 60

	MEASURE_MS = 30
	WARMUP_SAMPLES = 45
	DEFAULT_HUMIDITY = 50
	DEFAULT_TEMPERATURE = 25

	def __init__(self, i2c, climate=None, debug=False):
		super().__init__(debug)
		from voc_algorithm import VOCAlgorithm
		self.i2c = i2c
		self.climate = climate
		self.open()
		self._voc = VOCAlgorithm()
		self._voc.vocalgorithm_init()
		self._samples = 0

	def open(self):
		self._chip = _async_sgp40(self.i2c)
		self.errors = Sensor.errors + (self._chip.CRCException,)

	async def read(self):
		humidity, temperature = self._compensation()
		self._chip.start_raw(humidity=humidity, temperature=temperature)
		await asyncio.sleep_ms(self.MEASURE_MS)
		raw = self._chip.finish_raw()
		if raw in (0, 0xFFFF):
			raise SensorError(f"raw signal {raw} is no measurement")

		index = self._voc.vocalgorithm_process(raw)
		self._samples += 1
		if self._samples <= self.WARMUP_SAMPLES:
			index = None
		return {'voc_index': index, 'voc_raw': raw}

	def get_state(self):
		return self._voc._vocalgorithm_get_states(0, 0)

	def set_state(self, state):
		mean, std = state
		voc = self._voc
		voc._vocalgorithm__mean_variance_estimator__set_states(
			mean, std, voc._f16(self._PERSISTENCE_UPTIME_GAMMA))
		voc.params.msraw = mean

	_PERSISTENCE_UPTIME_GAMMA = 3 * 3600

	def _compensation(self):
		latest = self.climate.latest if self.climate else {}
		return (
			latest.get('humidity', self.DEFAULT_HUMIDITY),
			latest.get('temperature', self.DEFAULT_TEMPERATURE),
		)


class SensorSampler:
	def __init__(self, sensors, interval_ms=1000, reopen_after=3,
				 recover_bus=None, debug=False):
		self.sensors = list(sensors)
		self.interval_ms = interval_ms
		self.reopen_after = reopen_after
		self.recover_bus = recover_bus
		self.debug = debug
		self.readings = {}
		self.bus_recoveries = 0
		self._all_failing = 0
		self._recovering = 0
		self._sampled = asyncio.Event()

	async def sample(self):
		readings = {}
		for sensor in self.sensors:
			readings.update(await sensor.update())
		self.readings = readings
		if self.debug:
			print(f"Sensors: {readings}")
		self._recover()

		sampled, self._sampled = self._sampled, asyncio.Event()
		sampled.set()
		return readings

	def _recover(self):
		every = self.reopen_after
		all_failing = bool(self.sensors) and all(s.consecutive_failures for s in self.sensors)
		self._all_failing = self._all_failing + 1 if all_failing else 0
		if not all_failing and self._recovering:
			log.warning("I2C bus answering again after %d recoveries", self._recovering)
			self._recovering = 0

		if self.recover_bus and self._all_failing and self._all_failing % every == 0:
			if not self._recovering:
				log.warning("Every sensor failing: recovering the I2C bus until one answers")
			self._recovering += 1
			try:
				self.recover_bus()
				self.bus_recoveries += 1
			except Exception as e:
				if self._recovering == 1:
					log.warning("I2C bus recovery failed: %s", e)
			for sensor in self.sensors:
				self._reopen(sensor)
			return

		for sensor in self.sensors:
			if sensor.consecutive_failures and sensor.consecutive_failures % every == 0:
				self._reopen(sensor)

	def _reopen(self, sensor):
		try:
			sensor.reopen()
		except Exception as e:
			if self.debug:
				print(f"{sensor.name}: reopen failed: {e}")
			return
		if sensor.reopens == 1 or self.debug:
			log.warning("%s re-opened after %d failed reads", sensor.name, sensor.consecutive_failures)

	async def next(self):
		await self._sampled.wait()
		return self.readings

	async def run(self):
		while True:
			start = time.ticks_ms()
			await self.sample()
			elapsed = time.ticks_diff(time.ticks_ms(), start)
			await asyncio.sleep_ms(max(0, self.interval_ms - elapsed))


def recover_i2c(scl_pin, sda_pin, half_period_us=5):
	from machine import Pin

	sda = Pin(sda_pin, Pin.IN, Pin.PULL_UP)
	scl = Pin(scl_pin, Pin.OPEN_DRAIN)
	scl.value(1)
	pulses = 0
	while not sda.value() and pulses < 9:
		scl.value(0)
		time.sleep_us(half_period_us)
		scl.value(1)
		time.sleep_us(half_period_us)
		pulses += 1

	sda = Pin(sda_pin, Pin.OPEN_DRAIN)
	sda.value(0)
	time.sleep_us(half_period_us)
	scl.value(1)
	time.sleep_us(half_period_us)
	sda.value(1)
	time.sleep_us(half_period_us)
	return pulses


def _continuous_bme280(i2c, address):
	from bme280 import BME280, BME280_OSAMPLE_1

	class ContinuousBME280(BME280):
		_CTRL_HUM = 0xF2
		_CTRL_MEAS = 0xF4
		_CONFIG = 0xF5
		_DATA = 0xF7
		_MODE_NORMAL = 3
		_STANDBY_1000MS = 0b101 << 5
		_TEMP_RESET = 0x80000

		def __init__(self, i2c, address):
			super().__init__(mode=BME280_OSAMPLE_1, address=address, i2c=i2c)
			self.fresh = False
			self._write(self._CONFIG, self._STANDBY_1000MS)
			self._write(self._CTRL_HUM, self._mode_hum)
			self._write(
				self._CTRL_MEAS,
				self._mode_temp << 5 | self._mode_press << 2 | self._MODE_NORMAL,
			)

		def _write(self, register, value):
			self._l1_barray[0] = value
			self.i2c.writeto_mem(self.address, register, self._l1_barray)

		def read_raw_data(self, result):
			self.i2c.readfrom_mem_into(self.address, self._DATA, self._l8_barray)
			r = self._l8_barray
			result[0] = ((r[3] << 16) | (r[4] << 8) | r[5]) >> 4
			result[1] = ((r[0] << 16) | (r[1] << 8) | r[2]) >> 4
			result[2] = (r[6] << 8) | r[7]
			self.fresh = result[0] != self._TEMP_RESET

	return ContinuousBME280(i2c, address)


def _async_sgp40(i2c):
	import struct
	from math import ceil
	from sgp40 import SGP40

	def private(obj, name):
		return getattr(obj, '_SGP40' + name, None) or getattr(obj, name)

	class AsyncSGP40(SGP40):
		def start_raw(self, humidity, temperature):
			crc = private(self, '__crc')
			paramh = struct.pack(">H", ceil(humidity * 0xffff / 100))
			paramt = struct.pack(">H", ceil((temperature + 45) * 0xffff / 175))
			data = (
				paramh + bytes([crc(paramh[0], paramh[1])])
				+ paramt + bytes([crc(paramt[0], paramt[1])])
			)
			self.i2c.writeto_mem(self.addr, self.MEASUREMENT_RAW, data, addrsize=16)

		def finish_raw(self):
			raw = self.i2c.readfrom(self.addr, 3)
			private(self, '__check_crc')(raw)
			return struct.unpack(">H", raw[:2])[0]

	return AsyncSGP40(i2c)
