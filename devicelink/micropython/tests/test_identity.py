import base64
import json
import os
import tempfile
import unittest
from unittest import mock

import harness

from devicelink import identity
from devicelink.identity import ALGORITHM, Identity, read_mac


class IdentityTests(unittest.TestCase):
	def setUp(self):
		self.folder = tempfile.TemporaryDirectory()
		self.addCleanup(self.folder.cleanup)
		self.path = os.path.join(self.folder.name, "identity.json")

	def test_init_makes_and_keeps_a_seed_for_new_device(self):
		first = Identity(self.path, random=lambda n: bytes(range(n)))
		with open(self.path) as f:
			saved = json.load(f)
		self.assertEqual(saved["algorithm"], ALGORITHM)
		again = Identity(self.path, random=lambda n: b"\xff" * n)
		self.assertEqual(again.public_key, first.public_key)

	def test_init_makes_a_new_seed_for_unreadable_or_foreign_file(self):
		for content in ("not json", '{"algorithm": "hmac-sha256", "seed": "AAAA"}', '{"algorithm": "ed25519", "seed": "AAAA"}'):
			with self.subTest(content):
				with open(self.path, "w") as f:
					f.write(content)
				made = Identity(self.path, random=lambda n: bytes(range(n)))
				with open(self.path) as f:
					self.assertEqual(base64.b64decode(json.load(f)["seed"]), bytes(range(32)))
				self.assertEqual(len(base64.b64decode(made.public_key)), 32)

	def test_public_key_matches_conformance_seed(self):
		case = harness.cases()["signed_requests"][0]
		made = Identity(self.path, random=lambda n: base64.b64decode(case["seed"]))
		self.assertEqual(made.public_key, case["public_key"])

	def test_sign_matches_every_conformance_request(self):
		for case in harness.cases()["signed_requests"]:
			with self.subTest(case["method"]):
				made = Identity(self.path, random=lambda n: base64.b64decode(case["seed"]))
				self.assertEqual(made.sign(case["message"].encode()), case["signature"])
				os.remove(self.path)

	def test_read_mac_answers_hex_of_the_radio_address(self):
		radio = mock.Mock()
		radio.config.return_value = b"\x2c\xcf\x67\xb8\x00\xa7"
		with mock.patch("network.WLAN", return_value=radio):
			self.assertEqual(read_mac(), "2ccf67b800a7")

	def test_random_takes_bytes_from_the_hardware(self):
		self.assertEqual(len(identity._random(32)), 32)


if __name__ == "__main__":
	unittest.main()
