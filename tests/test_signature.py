import hashlib
import os
import re
import unittest

import harness  # noqa: F401

from corely import signature
from corely.signature import Ed25519SignatureProvider, SignatureError

RFC_8032 = [
	("9d61b19deffd5a60ba844af492ec2cc44449c5697b326919703bac031cae7f60",
	 "d75a980182b10ab7d54bfed3c964073a0ee172f3daa62325af021a68f707511a",
	 "",
	 "e5564300c360ac729086e2cc806e828a84877f1eb8e5d974d873e065224901555fb8821590a33bacc61e39701cf9b46bd25bf5f0595bbe24655141438e7a100b"),
	("4ccd089b28ff96da9db6c346ec114e0f5b8a319f35aba624da8cf6ed4fb8a6fb",
	 "3d4017c3e843895a92b70aa74d1b7ebc9c982ccf2ec4968cc0cd55f12af4660c",
	 "72",
	 "92a009a9f0d4cab8720e820b5f642540a2b27b5416503f8fb3762223ebdb69da085ac1e43e15996e458f3613d0f11d8c387b2eaeb4302aeeb00d291612bb0c00"),
]

SOURCE = os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "corely", "signature.py")


class Sha512Tests(unittest.TestCase):
	def test_matches_hashlib_for_every_padding_length(self):
		for length in list(range(0, 260)) + [1000]:
			data = bytes(i % 251 for i in range(length))
			with self.subTest(length):
				self.assertEqual(signature.sha512(data), hashlib.sha512(data).digest())


class Ed25519Tests(unittest.TestCase):
	def setUp(self):
		self.provider = Ed25519SignatureProvider()

	def test_public_key_matches_rfc_8032(self):
		for private, public, _, _ in RFC_8032:
			self.assertEqual(self.provider.public_key(bytes.fromhex(private)).hex(), public)

	def test_sign_matches_rfc_8032(self):
		for private, _, message, expected in RFC_8032:
			self.assertEqual(self.provider.sign(bytes.fromhex(message), bytes.fromhex(private)).hex(), expected)

	def test_verify_accepts_rfc_8032_signatures(self):
		for _, public, message, expected in RFC_8032:
			self.assertTrue(self.provider.verify(bytes.fromhex(message), bytes.fromhex(expected), bytes.fromhex(public)))

	def test_verify_refuses_changed_message_key_or_signature(self):
		_, public, message, expected = RFC_8032[1]
		public, message, expected = bytes.fromhex(public), bytes.fromhex(message), bytes.fromhex(expected)
		other = bytes.fromhex(RFC_8032[0][1])
		flipped = bytes([expected[0] ^ 1]) + expected[1:]
		big_s = expected[:32] + signature.Q.to_bytes(32, "little")
		for data, sig, key in ((b"\x73", expected, public), (message, expected, other), (message, flipped, public),
							   (message, big_s, public), (message, expected[:63], public), (message, expected, public[:31]),
							   (message, expected, b"\xff" * 32)):
			with self.subTest(data=data, sig=sig, key=key):
				self.assertFalse(self.provider.verify(data, sig, key))

	def test_sign_reuses_the_expanded_key_and_switches_for_another(self):
		first, second = bytes(range(32)), bytes(range(1, 33))
		a = self.provider.sign(b"x", first)
		b = self.provider.sign(b"x", second)
		self.assertTrue(self.provider.verify(b"x", a, self.provider.public_key(first)))
		self.assertTrue(self.provider.verify(b"x", b, self.provider.public_key(second)))
		self.assertNotEqual(a, b)

	def test_private_key_of_wrong_length_is_refused(self):
		with self.assertRaises(SignatureError):
			self.provider.sign(b"x", b"short")

	def test_create_keys_gives_a_working_pair(self):
		public, private = self.provider.create_keys()
		self.assertEqual((len(public), len(private)), (32, 32))
		self.assertTrue(self.provider.verify(b"x", self.provider.sign(b"x", private), public))

	def test_provider_name(self):
		self.assertEqual(Ed25519SignatureProvider.PROVIDER_NAME, "Ed25519")


class MicroPythonGapTests(unittest.TestCase):
	def test_source_uses_nothing_missing_from_micropython(self):
		with open(SOURCE, encoding="utf-8") as f:
			source = f.read()
		for pattern in (r"\.bit_length\(", r"\.hex\(", r"fromhex", r"to_bytes\([^)]*=", r"from_bytes\([^)]*="):
			with self.subTest(pattern):
				self.assertIsNone(re.search(pattern, source))


def _primes(count):
	found = []
	n = 2
	while len(found) < count:
		if all(n % p for p in found if p * p <= n):
			found.append(n)
		n += 1
	return found


def _root(n, k):
	x = 1 << ((n.bit_length() + k - 1) // k + 1)
	while True:
		y = ((k - 1) * x + n // (x ** (k - 1))) // k
		if y >= x:
			return x
		x = y


class ConstantTests(unittest.TestCase):
	def test_sha512_constants_are_the_cube_and_square_roots_of_the_first_primes(self):
		primes = _primes(80)
		mask = (1 << 64) - 1
		self.assertEqual(signature._SHA_K, tuple(_root(p << 192, 3) & mask for p in primes))
		self.assertEqual(signature._SHA_H, tuple(_root(p << 128, 2) & mask for p in primes[:8]))

	def test_curve_constants_follow_rfc_8032(self):
		p = 2 ** 255 - 19
		self.assertEqual(signature.P, p)
		self.assertEqual(signature.Q, 2 ** 252 + 27742317777372353535851937790883648493)
		self.assertEqual(signature.MASK64, (1 << 64) - 1)
		self.assertEqual(signature.D, -121665 * pow(121666, p - 2, p) % p)
		self.assertEqual(signature.SQRT_M1, pow(2, (p - 1) // 4, p))
		gy = 4 * pow(5, p - 2, p) % p
		self.assertEqual(signature.G, (signature._recover_x(gy, 0), gy, 1, signature._recover_x(gy, 0) * gy % p))
		self.assertEqual(signature.G[0] % 2, 0)


class MemoryRuleTests(unittest.TestCase):
	def test_no_module_level_container_is_filled_after_import(self):
		with open(SOURCE, encoding="utf-8") as f:
			source = f.read()
		for pattern in (r"^\w+\s*=\s*\{", r"^\w+\s*=\s*\[", r"^\w+\s*=\s*(dict|list)\(",
						r"^\s*global\s"):
			with self.subTest(pattern):
				self.assertIsNone(re.search(pattern, source, re.MULTILINE))
		for name, value in vars(signature).items():
			if name.startswith("__"):
				continue
			with self.subTest(name):
				self.assertNotIsInstance(value, (dict, list, set, bytearray))

	def test_expanded_key_is_stored_after_collecting_the_math(self):
		calls = []
		real = signature.gc.collect
		signature.gc.collect = lambda: calls.append(True)
		self.addCleanup(lambda: setattr(signature.gc, "collect", real))
		provider = Ed25519SignatureProvider()
		provider.public_key(bytes(range(32)))
		provider.public_key(bytes(range(32)))
		self.assertEqual(len(calls), 1)


if __name__ == "__main__":
	unittest.main()
