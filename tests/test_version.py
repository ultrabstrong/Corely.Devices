import json
import os
import unittest

import harness

import corely

PACKAGE_JSON = os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "package.json")


class VersionTest(unittest.TestCase):
	def test_version_matches_package_json(self):
		with open(PACKAGE_JSON, encoding="utf-8") as f:
			released = json.load(f)["version"]
		self.assertEqual(corely.__version__, released)


if __name__ == "__main__":
	unittest.main()
