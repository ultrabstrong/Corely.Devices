import base64
import unittest

import harness

from devicelink.request import (SIGNED_WINDOW_S, Headers, answer_versions, authority, days_from_civil, header,
	parse_http_date, signed_headers, signing_message, url_path)


class FakeIdentity:
	def __init__(self):
		self.signed = []

	def sign(self, message):
		self.signed.append(message)
		return "SIG"


class RequestTests(unittest.TestCase):
	def test_authority_is_the_lower_cased_host_and_port(self):
		self.assertEqual(authority("https://API.Example:8443/a?b#c"), "api.example:8443")
		self.assertEqual(authority("https://h?x"), "h")
		self.assertEqual(authority("https://user@h/x"), "user@h")

	def test_headers_names_every_header_from_the_prefix(self):
		cases = harness.cases()
		headers = Headers(cases["prefix"])
		self.assertEqual(headers.request_names(), cases["request_headers"])
		self.assertEqual(headers.answer_names(), cases["answer_headers"])
		self.assertEqual(headers.nearby_key, cases["nearby_key_header"])

	def test_request_names_lists_the_four_request_headers(self):
		self.assertEqual(Headers("X-A").request_names(), ["X-A-Time", "X-A-Signature", "X-A-Settings-Id", "X-A-Firmware"])

	def test_answer_names_lists_the_two_version_headers(self):
		self.assertEqual(Headers("X-A").answer_names(), ["X-A-Settings-Id", "X-A-Firmware"])

	def test_signing_message_matches_every_conformance_request(self):
		for case in harness.cases()["signed_requests"]:
			with self.subTest(case["method"]):
				message = signing_message(case["method"], case["path"], case["time"], case["body"].encode(),
					case["settings_id"], case["firmware"])
				self.assertEqual(message, case["message"].encode())

	def test_signed_headers_carries_time_signature_and_only_the_versions_it_has(self):
		identity = FakeIdentity()
		headers = Headers("X-A")
		full = signed_headers(identity, headers, "POST", "/p", 12.9, b"{}", "S", "F")
		self.assertEqual(full, {"X-A-Time": "12", "X-A-Signature": "SIG", "X-A-Settings-Id": "S", "X-A-Firmware": "F"})
		self.assertEqual(identity.signed[0], b"POST\n/p\n12\nS\nF\n{}")
		bare = signed_headers(identity, headers, "GET", "/p", 12)
		self.assertEqual(bare, {"X-A-Time": "12", "X-A-Signature": "SIG"})
		self.assertEqual(identity.signed[1], b"GET\n/p\n12\n\n\n")

	def test_answer_versions_reads_both_headers_in_any_case(self):
		headers = Headers("X-A")
		self.assertEqual(answer_versions({"x-a-settings-id": "S", "X-A-FIRMWARE": "F"}, headers), ("S", "F"))
		self.assertEqual(answer_versions(None, headers), (None, None))

	def test_header_finds_a_name_in_any_case_and_none_when_missing(self):
		self.assertEqual(header({"Date": "x"}, "date"), "x")
		self.assertIsNone(header({}, "date"))

	def test_url_path_keeps_the_path_and_query(self):
		self.assertEqual(url_path("https://h:1/a/b?c=1"), "/a/b?c=1")
		self.assertEqual(url_path("https://h"), "/")

	def test_days_from_civil_counts_days_since_1970(self):
		self.assertEqual(days_from_civil(1970, 1, 1), 0)
		self.assertEqual(days_from_civil(2000, 3, 1), 11017)
		self.assertEqual(days_from_civil(1969, 12, 31), -1)

	def test_parse_http_date_reads_gmt_and_refuses_anything_else(self):
		self.assertEqual(parse_http_date("Sun, 06 Nov 1994 08:49:37 GMT"), 784111777)
		for bad in ("Sun, 06 Nov 1994 08:49:37 PST", "garbage", None, "Sun, 06 Foo 1994 08:49:37 GMT"):
			with self.subTest(bad):
				self.assertIsNone(parse_http_date(bad))

	def test_signed_window_is_the_conformance_window(self):
		self.assertEqual(SIGNED_WINDOW_S, harness.cases()["signed_window_s"])


if __name__ == "__main__":
	unittest.main()
