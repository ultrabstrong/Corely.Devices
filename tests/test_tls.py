import asyncio
import os
import shutil
import sys
import tempfile
import types
import unittest
from unittest import mock

import harness  # noqa: F401

from corely import tls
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
	def __init__(self, status, body=b"", location=None):
		self.status = status
		self.headers = {"Date": "now"}
		self.location = location
		self._body = body
		self.content = self

	async def read(self, size=-1):
		if size < 0:
			body, self._body = self._body, b""
			return body
		chunk, self._body = self._body[:size], self._body[size:]
		return chunk


class _Requesting:
	def __init__(self, coroutine):
		self.coroutine = coroutine

	async def __aenter__(self):
		return await self.coroutine

	async def __aexit__(self, *exc):
		return False


class FakeSession:
	calls = []
	answers = []

	async def __aenter__(self):
		return self

	async def __aexit__(self, *exc):
		return False

	async def request_raw(self, method, url, data=None, json=None, ssl=None, params=None, headers={}):
		FakeSession.calls.append((method, url, data, headers, ssl))
		return FakeSession.answers.pop(0)

	async def _request(self, method, url, data, ssl, headers):
		redirects = 0
		while redirects < 2:
			answer = await self.request_raw(method, url, data, None, ssl, None, headers)
			if 301 <= answer.status <= 303:
				redirects += 1
				url = answer.location
				continue
			break
		return answer

	def request(self, method, url, data=None, headers=None, ssl=None):
		return _Requesting(self._request(method, url, data, ssl, headers))

	def get(self, url, ssl=None):
		return _Requesting(self._request("GET", url, None, ssl, {}))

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
		FakeSession.answers = []
		tls._single_request_session = None
		self.addCleanup(setattr, tls, "_single_request_session", None)
		self.roots = mock.Mock()
		self.roots.context.return_value = "context"
		self.https = VerifiedHttps(self.roots, timeout_ms=1000)
		self.modules = mock.patch.dict(sys.modules, {"aiohttp": types.SimpleNamespace(ClientSession=FakeSession)})
		self.modules.start()
		self.addCleanup(self.modules.stop)

	def test_request_answers_status_headers_and_body_over_verified_tls(self):
		FakeSession.answers = [FakeResponse(200, b"{}")]
		status, headers, body = asyncio.run(self.https("POST", "https://api.test/x", b"{}", {"A": "1"}))
		self.assertEqual((status, headers["Date"], body), (200, "now", b"{}"))
		self.assertEqual(FakeSession.calls, [("POST", "https://api.test/x", "{}", {"A": "1"}, "context")])

	def test_request_answers_a_refusal_as_it_is(self):
		FakeSession.answers = [FakeResponse(401, b"no")]
		self.assertEqual(asyncio.run(self.https("GET", "https://api.test/x", None, {}))[0], 401)

	def test_request_and_fetch_refuse_plain_http(self):
		with self.assertRaises(TlsError):
			asyncio.run(self.https("GET", "http://api.test/x", None, {}))
		with self.assertRaises(TlsError):
			asyncio.run(self.https.fetch("http://api.test/x", lambda d: None))
		self.assertEqual(FakeSession.calls, [])

	def test_a_followed_redirect_is_refused_before_the_second_request(self):
		for status in (301, 302, 303):
			for call in (lambda: self.https("POST", "https://api.test/x", b"{}", {"S": "sig"}),
						 lambda: self.https.fetch("https://api.test/f", lambda d: None)):
				with self.subTest(status=status):
					FakeSession.calls = []
					FakeSession.answers = [FakeResponse(status, location="http://evil.test/x"), FakeResponse(200, b"x")]
					with self.assertRaises(HttpStatusError):
						asyncio.run(call())
					self.assertEqual(len(FakeSession.calls), 1)

	def test_any_other_redirect_status_is_an_error(self):
		for status in (300, 304, 307, 308):
			for call in (lambda: self.https("GET", "https://api.test/x", None, {}),
						 lambda: self.https.fetch("https://api.test/f", lambda d: None)):
				with self.subTest(status=status):
					FakeSession.answers = [FakeResponse(status, location="https://other.test/")]
					with self.assertRaises(HttpStatusError) as caught:
						asyncio.run(call())
					self.assertEqual(caught.exception.status, status)

	def test_fetch_hands_the_body_over_in_chunks(self):
		FakeSession.answers = [FakeResponse(200, b"abcdefghij")]
		chunks = []
		asyncio.run(self.https.fetch("https://api.test/f", chunks.append, chunk_size=4))
		self.assertEqual(chunks, [b"abcd", b"efgh", b"ij"])

	def test_fetch_raises_status_error_for_anything_but_200(self):
		FakeSession.answers = [FakeResponse(404)]
		with self.assertRaises(HttpStatusError) as caught:
			asyncio.run(self.https.fetch("https://api.test/f", lambda d: None))
		self.assertEqual(caught.exception.status, 404)
		self.assertIsInstance(caught.exception, OSError)

if __name__ == "__main__":
	unittest.main()
