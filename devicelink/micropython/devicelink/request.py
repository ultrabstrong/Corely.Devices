SIGNED_WINDOW_S = 300

_MONTHS = ("Jan", "Feb", "Mar", "Apr", "May", "Jun", "Jul", "Aug", "Sep", "Oct", "Nov", "Dec")


class Headers:
	def __init__(self, prefix):
		self.time = prefix + "-Time"
		self.signature = prefix + "-Signature"
		self.settings_id = prefix + "-Settings-Id"
		self.firmware = prefix + "-Firmware"
		self.nearby_key = prefix + "-Nearby-Key"

	def request_names(self):
		return [self.time, self.signature, self.settings_id, self.firmware]

	def answer_names(self):
		return [self.settings_id, self.firmware]


def signing_message(method, path, t, body=b"", settings_id=None, firmware=None):
	return "{}\n{}\n{}\n{}\n{}\n".format(method, path, int(t), settings_id or "", firmware or "").encode() + (body or b"")


def signed_headers(identity, headers, method, path, t, body=None, settings_id=None, firmware=None):
	message = signing_message(method, path, t, body or b"", settings_id, firmware)
	signed = {headers.time: str(int(t)), headers.signature: identity.sign(message)}
	if settings_id:
		signed[headers.settings_id] = settings_id
	if firmware:
		signed[headers.firmware] = firmware
	return signed


def answer_versions(found, headers):
	return header(found, headers.settings_id), header(found, headers.firmware)


def header(found, name):
	name = name.lower()
	for key in found or {}:
		if key.lower() == name:
			return found[key]
	return None


def authority(url):
	return url.split("://", 1)[-1].split("/", 1)[0].split("?", 1)[0].split("#", 1)[0].lower()


def url_path(url):
	rest = url.split("://", 1)[-1]
	slash = rest.find("/")
	return rest[slash:] if slash >= 0 else "/"


def days_from_civil(y, m, d):
	y -= m <= 2
	era = (y if y >= 0 else y - 399) // 400
	yoe = y - era * 400
	doy = (153 * (m + (-3 if m > 2 else 9)) + 2) // 5 + d - 1
	doe = yoe * 365 + yoe // 4 - yoe // 100 + doy
	return era * 146097 + doe - 719468


def parse_http_date(value):
	try:
		_, day, month, year, clock, zone = value.split()
		if zone != "GMT":
			return None
		hours, minutes, seconds = (int(p) for p in clock.split(":"))
		days = days_from_civil(int(year), _MONTHS.index(month) + 1, int(day))
		return days * 86400 + hours * 3600 + minutes * 60 + seconds
	except (AttributeError, ValueError):
		return None
