import gc

P = 0x7fffffffffffffffffffffffffffffffffffffffffffffffffffffffffffffed
Q = 0x1000000000000000000000000000000014def9dea2f79cd65812631a5cf5d3ed
MASK64 = 0xffffffffffffffff
KEY_BYTES = 32
SIGNATURE_BYTES = 64
D = 0x52036cee2b6ffe738cc740797779e89800700a4d4141d8ab75eb4dca135978a3
SQRT_M1 = 0x2b8324804fc1df0b2b4d00993dfbd7a72f431806ad2fe478c4ee1b274a0ea0b0
G = (
	0x216936d3cd6e53fec0a4e231fdd6dc5c692cc7609525a7b2c9562d608f25d51a,
	0x6666666666666666666666666666666666666666666666666666666666666658,
	0x1,
	0x67875f0fd78b766566ea4e8e64abe37d20f09f80775152f56dde8ab3a5b7dda3,
)
_SHA_K = (
	0x428a2f98d728ae22, 0x7137449123ef65cd, 0xb5c0fbcfec4d3b2f, 0xe9b5dba58189dbbc,
	0x3956c25bf348b538, 0x59f111f1b605d019, 0x923f82a4af194f9b, 0xab1c5ed5da6d8118,
	0xd807aa98a3030242, 0x12835b0145706fbe, 0x243185be4ee4b28c, 0x550c7dc3d5ffb4e2,
	0x72be5d74f27b896f, 0x80deb1fe3b1696b1, 0x9bdc06a725c71235, 0xc19bf174cf692694,
	0xe49b69c19ef14ad2, 0xefbe4786384f25e3, 0xfc19dc68b8cd5b5, 0x240ca1cc77ac9c65,
	0x2de92c6f592b0275, 0x4a7484aa6ea6e483, 0x5cb0a9dcbd41fbd4, 0x76f988da831153b5,
	0x983e5152ee66dfab, 0xa831c66d2db43210, 0xb00327c898fb213f, 0xbf597fc7beef0ee4,
	0xc6e00bf33da88fc2, 0xd5a79147930aa725, 0x6ca6351e003826f, 0x142929670a0e6e70,
	0x27b70a8546d22ffc, 0x2e1b21385c26c926, 0x4d2c6dfc5ac42aed, 0x53380d139d95b3df,
	0x650a73548baf63de, 0x766a0abb3c77b2a8, 0x81c2c92e47edaee6, 0x92722c851482353b,
	0xa2bfe8a14cf10364, 0xa81a664bbc423001, 0xc24b8b70d0f89791, 0xc76c51a30654be30,
	0xd192e819d6ef5218, 0xd69906245565a910, 0xf40e35855771202a, 0x106aa07032bbd1b8,
	0x19a4c116b8d2d0c8, 0x1e376c085141ab53, 0x2748774cdf8eeb99, 0x34b0bcb5e19b48a8,
	0x391c0cb3c5c95a63, 0x4ed8aa4ae3418acb, 0x5b9cca4f7763e373, 0x682e6ff3d6b2b8a3,
	0x748f82ee5defb2fc, 0x78a5636f43172f60, 0x84c87814a1f0ab72, 0x8cc702081a6439ec,
	0x90befffa23631e28, 0xa4506cebde82bde9, 0xbef9a3f7b2c67915, 0xc67178f2e372532b,
	0xca273eceea26619c, 0xd186b8c721c0c207, 0xeada7dd6cde0eb1e, 0xf57d4f7fee6ed178,
	0x6f067aa72176fba, 0xa637dc5a2c898a6, 0x113f9804bef90dae, 0x1b710b35131c471b,
	0x28db77f523047d84, 0x32caab7b40c72493, 0x3c9ebe0a15c9bebc, 0x431d67c49c100d4c,
	0x4cc5d4becb3e42b6, 0x597f299cfc657e2a, 0x5fcb6fab3ad6faec, 0x6c44198c4a475817,
)
_SHA_H = (
	0x6a09e667f3bcc908, 0xbb67ae8584caa73b, 0x3c6ef372fe94f82b, 0xa54ff53a5f1d36f1,
	0x510e527fade682d1, 0x9b05688c2b3e6c1f, 0x1f83d9abfb41bd6b, 0x5be0cd19137e2179,
)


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


def _rotr(x, n):
	return ((x >> n) | (x << (64 - n))) & MASK64


def sha512(message):
	k = _SHA_K
	h = list(_SHA_H)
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
			public = _compress(_multiply(a, G))
			prefix = h[32:]
			self._expanded = None
			self._private = None
			gc.collect()
			self._expanded = (a, prefix, public)
			self._private = private
		return self._expanded
