import json
import os
import unittest

import harness

import devicelink


class VersionTests(unittest.TestCase):
	def test_package_version_matches_package_json(self):
		with open(os.path.join(harness.PACKAGE_DIR, "package.json")) as f:
			self.assertEqual(devicelink.__version__, json.load(f)["version"])


if __name__ == "__main__":
	unittest.main()
