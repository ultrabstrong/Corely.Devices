import asyncio
import os
import shutil
import sys
import tempfile
import types
import unittest
from unittest import mock

import harness  # noqa: F401

from corely.tls import HttpStatusError, TlsError, TrustedRoots, VerifiedHttps


class FakeContext:
	def __init__(self, protocol):
		self.protocol = protocol
		self.verify_mode = None
		self.roots = []

	def load_verify_locations(self, cadata):
		self.roots.append(cadata)


def fake_ssl():
	return types.SimpleNamespace(SSLContext=FakeContext, PROTOCOL_TLS_CLIENT=2, CERT_REQUIRED=7)


class FakeResponse:
	def __init__(self, status, body):
		self.status = status
		self.headers = {"Date": "now"}
		self._body = body
		self.content = self

	async def read(self, size=-1):
		if size < 0:
			body, self._body = self._body, b""
			return body
		chunk, self._body = self._body[:size], self._body[size:]
		return chunk

	async def __aenter__(self):
		return self

	async def __aexit__(self, *exc):
		return False


class FakeSession:
	calls = []
	response = None

	async def __aenter__(self):
		return self

	async def __aexit__(self, *exc):
		return False

	def request(self, method, url, data=None, headers=None, ssl=None):
		FakeSession.calls.append((method, url, data, headers, ssl))
		return FakeSession.response

	def get(self, url, ssl=None):
		FakeSession.calls.append(("GET", url, None, None, ssl))
		return FakeSession.response


class TrustedRootsTests(unittest.TestCase):
	def setUp(self):
		self.dir = tempfile.mkdtemp().replace(os.sep, "/")
		for name, data in (("b.der", b"B"), ("a.der", b"A"), ("notes.txt", b"x"), ("empty.der", b"")):
			with open(self.dir + "/" + name, "wb") as f:
				f.write(data)

	def tearDown(self):
		shutil.rmtree(self.dir)

	def test_files_lists_der_roots_in_order_then_the_extra(self):
		roots = TrustedRoots(self.dir, extra=self.dir + "/extra.der")
		self.assertEqual(roots.files(), [self.dir + "/a.der", self.dir + "/b.der", self.dir + "/empty.der",
			self.dir + "/extra.der"])

	def test_load_skips_missing_and_empty_files(self):
		self.assertEqual(TrustedRoots(self.dir, extra=self.dir + "/missing.der").load(), [b"A", b"B"])

	def test_files_is_empty_for_a_missing_folder(self):
		self.assertEqual(TrustedRoots(self.dir + "/nowhere").files(), [])

	def test_context_loads_each_root_once_and_requires_a_certificate(self):
		roots = TrustedRoots(self.dir)
		with mock.patch.dict(sys.modules, {"ssl": fake_ssl()}):
			context = roots.context()
			self.assertIs(roots.context(), context)
		self.assertEqual((context.roots, context.verify_mode), ([b"A", b"B"], 7))

	def test_context_refuses_no_roots(self):
		with self.assertRaises(TlsError):
			TrustedRoots(self.dir + "/nowhere").context()


class VerifiedHttpsTests(unittest.TestCase):
	def setUp(self):
		FakeSession.calls = []
		self.roots = mock.Mock()
		self.roots.context.return_value = "context"
		self.https = VerifiedHttps(self.roots, timeout_ms=1000)
		self.modules = mock.patch.dict(sys.modules, {"aiohttp": types.SimpleNamespace(ClientSession=FakeSession)})
		self.modules.start()
		self.addCleanup(self.modules.stop)

	def test_request_answers_status_headers_and_body_over_verified_tls(self):
		FakeSession.response = FakeResponse(200, b"{}")
		status, headers, body = asyncio.run(self.https("POST", "https://api.test/x", b"{}", {"A": "1"}))
		self.assertEqual((status, headers["Date"], body), (200, "now", b"{}"))
		self.assertEqual(FakeSession.calls, [("POST", "https://api.test/x", "{}", {"A": "1"}, "context")])

	def test_request_and_fetch_refuse_plain_http(self):
		with self.assertRaises(TlsError):
			asyncio.run(self.https("GET", "http://api.test/x", None, {}))
		with self.assertRaises(TlsError):
			asyncio.run(self.https.fetch("http://api.test/x", lambda d: None))
		self.assertEqual(FakeSession.calls, [])

	def test_fetch_hands_the_body_over_in_chunks(self):
		FakeSession.response = FakeResponse(200, b"abcdefghij")
		chunks = []
		asyncio.run(self.https.fetch("https://api.test/f", chunks.append, chunk_size=4))
		self.assertEqual(chunks, [b"abcd", b"efgh", b"ij"])

	def test_fetch_raises_status_error_for_anything_but_200(self):
		FakeSession.response = FakeResponse(404, b"")
		with self.assertRaises(HttpStatusError) as caught:
			asyncio.run(self.https.fetch("https://api.test/f", lambda d: None))
		self.assertEqual(caught.exception.status, 404)
		self.assertIsInstance(caught.exception, OSError)


if __name__ == "__main__":
	unittest.main()
