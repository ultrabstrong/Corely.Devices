import base64
import hashlib
import struct

from cryptography.exceptions import InvalidSignature, InvalidTag
from cryptography.hazmat.primitives.asymmetric.ed25519 import Ed25519PublicKey
from cryptography.hazmat.primitives.asymmetric.x25519 import X25519PrivateKey, X25519PublicKey
from cryptography.hazmat.primitives.ciphers.aead import ChaCha20Poly1305

KEY_BYTES = 32
COUNTER_BYTES = 8
NONCE_PAD = bytes(4)


class SealError(Exception):
	pass


def encode(data):
	return base64.b64encode(data).decode()


def transcript(challenge, app_share, device_share):
	return hashlib.sha256("session\n{}\n{}\n{}".format(challenge, app_share, device_share).encode()).digest()


def derive(shared, digest):
	keys = hashlib.blake2b(shared + digest).digest()
	return keys[:KEY_BYTES], keys[KEY_BYTES:]


class Offer:
	def __init__(self, secret=None):
		self._secret = X25519PrivateKey.from_private_bytes(secret) if secret else X25519PrivateKey.generate()
		self.share = encode(self._secret.public_key().public_bytes_raw())

	def accept(self, hello, public_key):
		digest = transcript(hello["challenge"], self.share, hello["share"])
		try:
			Ed25519PublicKey.from_public_bytes(base64.b64decode(public_key)).verify(
				base64.b64decode(hello["session"]), digest)
		except InvalidSignature:
			raise SealError("the share is not signed by the device's key") from None
		shared = self._secret.exchange(X25519PublicKey.from_public_bytes(base64.b64decode(hello["share"])))
		return Session(*derive(shared, digest))


class Session:
	def __init__(self, send_key, receive_key):
		self._send = ChaCha20Poly1305(send_key)
		self._receive = ChaCha20Poly1305(receive_key)
		self.sent = 0
		self.received = 0

	def seal(self, plaintext):
		self.sent += 1
		counter = struct.pack(">Q", self.sent)
		return base64.b64encode(counter + self._send.encrypt(NONCE_PAD + counter, plaintext, None))

	def open(self, line):
		data = base64.b64decode(line)
		counter, body = data[:COUNTER_BYTES], data[COUNTER_BYTES:]
		if len(counter) < COUNTER_BYTES or struct.unpack(">Q", counter)[0] <= self.received:
			raise SealError("the counter did not rise")
		try:
			plaintext = self._receive.decrypt(NONCE_PAD + counter, body, None)
		except InvalidTag:
			raise SealError("the line does not open") from None
		self.received = struct.unpack(">Q", counter)[0]
		return plaintext
