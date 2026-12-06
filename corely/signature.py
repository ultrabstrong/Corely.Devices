P = 2 ** 255 - 19
Q = 2 ** 252 + 27742317777372353535851937790883648493
MASK64 = (1 << 64) - 1
KEY_BYTES = 32
SIGNATURE_BYTES = 64

_sha = {}


class SignatureError(Exception):
	pass


def _pow(base, exponent, modulus):
	result = 1
	base %= modulus
	while exponent:
		if exponent & 1:
			result = result * base % modulus
		base = base * base % modulus
		exponent >>= 1
	return result


def _inverse(x):
	return _pow(x, P - 2, P)


def _bits(n):
	count = 0
	while n:
		n >>= 1
		count += 1
	return count


def _root(n, k):
	x = 1 << ((_bits(n) + k - 1) // k + 1)
	while True:
		y = ((k - 1) * x + n // (x ** (k - 1))) // k
		if y >= x:
			return x
		x = y


def _primes(count):
	found = []
	n = 2
	while len(found) < count:
		if all(n % p for p in found if p * p <= n):
			found.append(n)
		n += 1
	return found


def _constants():
	if not _sha:
		primes = _primes(80)
		_sha["k"] = [_root(p << 192, 3) & MASK64 for p in primes]
		_sha["h"] = [_root(p << 128, 2) & MASK64 for p in primes[:8]]
	return _sha


def _rotr(x, n):
	return ((x >> n) | (x << (64 - n))) & MASK64


def sha512(message):
	constants = _constants()
	k = constants["k"]
	h = list(constants["h"])
	length = len(message)
	padded = bytes(message) + b"\x80" + bytes((111 - length) % 128) + (length * 8).to_bytes(16, "big")
	for start in range(0, len(padded), 128):
		w = [int.from_bytes(padded[start + i * 8:start + i * 8 + 8], "big") for i in range(16)]
		for i in range(16, 80):
			s0 = _rotr(w[i - 15], 1) ^ _rotr(w[i - 15], 8) ^ (w[i - 15] >> 7)
			s1 = _rotr(w[i - 2], 19) ^ _rotr(w[i - 2], 61) ^ (w[i - 2] >> 6)
			w.append((w[i - 16] + s0 + w[i - 7] + s1) & MASK64)
		a, b, c, d, e, f, g, hh = h
		for i in range(80):
			s1 = _rotr(e, 14) ^ _rotr(e, 18) ^ _rotr(e, 41)
			choice = (e & f) ^ ((e ^ MASK64) & g)
			t1 = (hh + s1 + choice + k[i] + w[i]) & MASK64
			s0 = _rotr(a, 28) ^ _rotr(a, 34) ^ _rotr(a, 39)
			majority = (a & b) ^ (a & c) ^ (b & c)
			t2 = (s0 + majority) & MASK64
			hh, g, f, e, d, c, b, a = g, f, e, (d + t1) & MASK64, c, b, a, (t1 + t2) & MASK64
		h = [(x + y) & MASK64 for x, y in zip(h, (a, b, c, d, e, f, g, hh))]
	return b"".join(x.to_bytes(8, "big") for x in h)


def _hash_mod_q(data):
	return int.from_bytes(sha512(data), "little") % Q


D = -121665 * _inverse(121666) % P
SQRT_M1 = _pow(2, (P - 1) // 4, P)


def _add(p1, p2):
	a = (p1[1] - p1[0]) * (p2[1] - p2[0]) % P
	b = (p1[1] + p1[0]) * (p2[1] + p2[0]) % P
	c = 2 * p1[3] * p2[3] * D % P
	d = 2 * p1[2] * p2[2] % P
	e, f, g, h = b - a, d - c, d + c, b + a
	return (e * f % P, g * h % P, f * g % P, e * h % P)


def _multiply(scalar, point):
	result = (0, 1, 1, 0)
	while scalar:
		if scalar & 1:
			result = _add(result, point)
		point = _add(point, point)
		scalar >>= 1
	return result


def _same(p1, p2):
	return (p1[0] * p2[2] - p2[0] * p1[2]) % P == 0 and (p1[1] * p2[2] - p2[1] * p1[2]) % P == 0


def _recover_x(y, sign):
	if y >= P:
		return None
	x2 = (y * y - 1) * _inverse(D * y * y + 1) % P
	if x2 == 0:
		return None if sign else 0
	x = _pow(x2, (P + 3) // 8, P)
	if (x * x - x2) % P:
		x = x * SQRT_M1 % P
	if (x * x - x2) % P:
		return None
	if (x & 1) != sign:
		x = P - x
	return x


def _compress(point):
	z = _inverse(point[2])
	x = point[0] * z % P
	y = point[1] * z % P
	return (y | ((x & 1) << 255)).to_bytes(32, "little")


def _decompress(data):
	if len(data) != 32:
		return None
	y = int.from_bytes(data, "little")
	sign = y >> 255
	y &= (1 << 255) - 1
	x = _recover_x(y, sign)
	if x is None:
		return None
	return (x, y, 1, x * y % P)


_GY = 4 * _inverse(5) % P
_GX = _recover_x(_GY, 0)
G = (_GX, _GY, 1, _GX * _GY % P)


def _random(count):
	import os
	return os.urandom(count)


class Ed25519SignatureProvider:
	PROVIDER_NAME = "Ed25519"

	def __init__(self):
		self._private = None
		self._expanded = None

	def create_keys(self):
		private = _random(KEY_BYTES)
		return self.public_key(private), private

	def public_key(self, private):
		return self._expand(private)[2]

	def sign(self, data, private):
		a, prefix, public = self._expand(private)
		r = _hash_mod_q(prefix + data)
		big_r = _compress(_multiply(r, G))
		s = (r + _hash_mod_q(big_r + public + data) * a) % Q
		return big_r + s.to_bytes(32, "little")

	def verify(self, data, signature, public):
		if len(public) != KEY_BYTES or len(signature) != SIGNATURE_BYTES:
			return False
		a = _decompress(public)
		r = _decompress(signature[:32])
		if a is None or r is None:
			return False
		s = int.from_bytes(signature[32:], "little")
		if s >= Q:
			return False
		h = _hash_mod_q(signature[:32] + public + data)
		return _same(_multiply(s, G), _add(r, _multiply(h, a)))

	def _expand(self, private):
		private = bytes(private)
		if len(private) != KEY_BYTES:
			raise SignatureError("a private key is 32 bytes")
		if self._private != private:
			h = sha512(private)
			a = int.from_bytes(h[:32], "little")
			a &= (1 << 254) - 8
			a |= 1 << 254
			self._expanded = (a, h[32:], _compress(_multiply(a, G)))
			self._private = private
		return self._expanded
