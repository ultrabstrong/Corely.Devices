import binascii
import hashlib
import json
import os

SEED_BYTES = 32
ALGORITHM = "ed25519"


def read_mac():
	import network
	wlan = network.WLAN(network.STA_IF)
	return binascii.hexlify(wlan.config("mac")).decode()


def _random(n):
	return os.urandom(n)


class Identity:
	algorithm = ALGORITHM

	def __init__(self, path, random=_random):
		from corely.signature import Ed25519SignatureProvider
		self.path = path
		self._provider = Ed25519SignatureProvider()
		self._seed = self._load() or self._make(random)
		self._public = self._provider.public_key(self._seed)

	def _load(self):
		try:
			with open(self.path) as f:
				saved = json.load(f)
			if saved.get("algorithm") != ALGORITHM:
				return None
			seed = binascii.a2b_base64(saved["seed"])
			return seed if len(seed) == SEED_BYTES else None
		except (OSError, ValueError, KeyError, TypeError, AttributeError):
			return None

	def _make(self, random):
		seed = random(SEED_BYTES)
		with open(self.path, "w") as f:
			json.dump({"algorithm": ALGORITHM, "seed": _b64(seed)}, f)
		return seed

	@property
	def public_key(self):
		return _b64(self._public)

	def sign(self, message):
		return _b64(self._provider.sign(hashlib.sha256(message).digest(), self._seed))


def _b64(data):
	return binascii.b2a_base64(data).decode().strip()
