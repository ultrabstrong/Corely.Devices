import os
import sys
import time

WARNING = 30


def _size(path):
	try:
		return os.stat(path)[6]
	except OSError:
		return 0


def _remove(path):
	try:
		os.remove(path)
	except OSError:
		pass


def boot_number(path):
	try:
		with open(path) as f:
			count = int(f.read().strip() or 0)
	except (OSError, ValueError):
		count = 0
	count += 1
	with open(path, "w") as f:
		f.write(str(count))
	return count


def utc_stamp(seconds=None):
	t = time.gmtime(time.time() if seconds is None else seconds)
	return "{:04d}-{:02d}-{:02d}T{:02d}:{:02d}:{:02d}Z".format(*t[:6])


def format_exception(error):
	if hasattr(sys, "print_exception"):
		import io
		buf = io.StringIO()
		sys.print_exception(error, buf)
		return buf.getvalue().rstrip()
	import traceback
	return "".join(traceback.format_exception(type(error), error, error.__traceback__)).rstrip()


class RotatingFileHandler:
	def __init__(self, path, max_bytes=16384, backups=3, level=WARNING, boot=0,
				 uptime_s=None, wall_clock=None):
		self.path = path
		self.max_bytes = max_bytes
		self.backups = backups
		self.level = level
		self.boot = boot
		self.uptime_s = uptime_s or (lambda: time.ticks_ms() / 1000)
		self.wall_clock = wall_clock
		self._size = _size(path)

	def setLevel(self, level):
		self.level = level

	def setFormatter(self, formatter):
		pass

	def close(self):
		pass

	def format(self, record):
		message = getattr(record, "message", None)
		if message is None:
			message = record.getMessage()
		line = "#{} +{:.1f}s {} {}: {}".format(
			self.boot, self.uptime_s(), record.levelname, record.name, message)
		stamp = self.wall_clock() if self.wall_clock else None
		return "{} {}".format(stamp, line) if stamp else line

	def emit(self, record):
		if record.levelno < self.level:
			return
		line = self.format(record) + "\n"
		if self._size and self._size + len(line) > self.max_bytes:
			self.rotate()
		with open(self.path, "a") as f:
			f.write(line)
		self._size += len(line)

	def handle(self, record):
		self.emit(record)

	def rotate(self):
		_remove(self.backup(self.backups))
		for n in range(self.backups - 1, 0, -1):
			try:
				os.rename(self.backup(n), self.backup(n + 1))
			except OSError:
				pass
		if self.backups:
			try:
				os.rename(self.path, self.backup(1))
			except OSError:
				pass
		else:
			_remove(self.path)
		self._size = 0

	def clear(self):
		_remove(self.path)
		for n in range(1, self.backups + 1):
			_remove(self.backup(n))
		self._size = 0

	def backup(self, n):
		return "{}.{}".format(self.path, n)

	def closed_files(self):
		files = []
		for n in range(self.backups, 0, -1):
			if _size(self.backup(n)):
				files.append(self.backup(n))
		return files

	def total_bytes(self):
		return _size(self.path) + sum(_size(self.backup(n)) for n in range(1, self.backups + 1))

	def tail(self, lines=3, max_read=1024):
		size = _size(self.path)
		if not size:
			return []
		with open(self.path) as f:
			start = max(0, size - max_read)
			f.seek(start)
			text = f.read()
		found = text.split("\n")
		if start:
			found = found[1:]
		return [line for line in found if line][-lines:]
