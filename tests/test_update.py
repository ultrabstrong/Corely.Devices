"""Over-the-air download and staging, against a fake web server."""

import asyncio
import hashlib
import json
import os
import shutil
import tempfile
import unittest

import harness  # noqa: F401

from corely import update
from corely.update import Updater, UpdateError


def entry(path, data):
	return {'path': path, 'size': len(data), 'sha256': hashlib.sha256(data).hexdigest()}


class FakeServer:
	"""Serves a release from a dict, in small chunks like a real socket."""

	def __init__(self, files, version='v2'):
		self.files = dict(files)
		self.manifest = {'version': version, 'files': [entry(p, d) for p, d in files.items()]}
		self.requests = []

	async def fetch(self, url, sink):
		path = url.split('/', 3)[3]
		self.requests.append(path)
		if path == 'manifest.json':
			body = json.dumps(self.manifest).encode()
		elif path in self.files:
			body = self.files[path]
		else:
			raise UpdateError(url + ' answered 404')
		for start in range(0, len(body), 7):
			await asyncio.sleep(0)
			sink(body[start:start + 7])


class UpdaterTests(unittest.IsolatedAsyncioTestCase):
	def setUp(self):
		self.dir = tempfile.mkdtemp().replace(os.sep, '/')
		self.staging = self.dir + '/update'
		self.server = FakeServer({
			'main.py': b'print("v2")\n',
			'lib/corely/led.py': b'# led v2\n' * 50,
		})

	def tearDown(self):
		shutil.rmtree(self.dir)

	def updater(self, version='v1', free=10 ** 6):
		return Updater('http://pc:8000', version, staging=self.staging,
			fetch=self.server.fetch, free_bytes=lambda: free)

	def read(self, path):
		with open(self.staging + '/' + path, 'rb') as f:
			return f.read()

	async def test_up_to_date_is_none(self):
		self.assertIsNone(await self.updater(version='v2').check())

	async def test_a_new_version_is_offered(self):
		manifest = await self.updater().check()

		self.assertEqual(manifest['version'], 'v2')

	async def test_downloads_and_stages_every_file(self):
		updater = self.updater()
		manifest = await updater.check()
		seen = []

		await updater.download(manifest, progress=lambda done, total: seen.append((done, total)))
		updater.stage(manifest)

		self.assertEqual(self.read('main.py'), b'print("v2")\n')
		self.assertEqual(self.read('lib/corely/led.py'), b'# led v2\n' * 50)
		self.assertEqual(self.read('READY'), b'v2')
		self.assertEqual(seen, [(1, 2), (2, 2)])

	async def test_a_corrupted_file_throws_the_download_away(self):
		updater = self.updater()
		manifest = await updater.check()
		self.server.files['main.py'] = b'print("tampered")\n'

		with self.assertRaises(UpdateError):
			await updater.download(manifest)

		self.assertFalse(os.path.exists(self.staging))

	async def test_a_missing_file_throws_the_download_away(self):
		updater = self.updater()
		manifest = await updater.check()
		del self.server.files['lib/corely/led.py']

		with self.assertRaises(UpdateError):
			await updater.download(manifest)

		self.assertFalse(os.path.exists(self.staging))

	async def test_refuses_what_will_not_fit(self):
		updater = self.updater(free=1000)
		manifest = await updater.check()

		with self.assertRaises(UpdateError):
			await updater.download(manifest)

		self.assertEqual(self.server.requests, ['manifest.json'])

	async def test_rejects_paths_outside_the_filesystem(self):
		self.server.manifest['files'].append(entry('../boot.py', b'x'))

		with self.assertRaises(UpdateError):
			await self.updater().check()

	async def test_an_unreachable_server_is_an_update_error(self):
		async def fetch(url, sink):
			raise OSError(113)

		updater = Updater('http://pc:8000', 'v1', staging=self.staging, fetch=fetch)

		with self.assertRaises(UpdateError):
			await updater.check()


class HelperTests(unittest.TestCase):
	def test_join(self):
		self.assertEqual(update.join('/', 'main.py'), '/main.py')
		self.assertEqual(update.join('/update', 'lib/x.py'), '/update/lib/x.py')


RELEASE_KEY = bytes(range(32))
OTHER_KEY = bytes(range(1, 33))


def public_of(private):
	from corely.signature import Ed25519SignatureProvider
	return Ed25519SignatureProvider().public_key(private)


class SignedUpdateTests(unittest.IsolatedAsyncioTestCase):
	def setUp(self):
		self.dir = tempfile.mkdtemp().replace(os.sep, '/')
		self.server = FakeServer({'main.py': b'print("v2")\n'})

	def tearDown(self):
		shutil.rmtree(self.dir)

	def updater(self, public_key):
		return Updater('https://pc', 'v1', staging=self.dir + '/update', fetch=self.server.fetch,
			free_bytes=lambda: 10 ** 6, public_key=public_key)

	async def test_a_signed_manifest_is_offered(self):
		self.server.manifest['signature'] = update.sign_manifest(self.server.manifest, RELEASE_KEY)

		manifest = await self.updater(public_of(RELEASE_KEY)).check()

		self.assertEqual(manifest['version'], 'v2')

	async def test_the_public_key_may_be_hex(self):
		self.server.manifest['signature'] = update.sign_manifest(self.server.manifest, RELEASE_KEY)

		manifest = await self.updater(public_of(RELEASE_KEY).hex()).check()

		self.assertEqual(manifest['version'], 'v2')

	async def test_an_unsigned_or_wrongly_signed_manifest_is_refused_before_any_download(self):
		good = update.sign_manifest(self.server.manifest, RELEASE_KEY)
		for signature in (None, update.sign_manifest(self.server.manifest, OTHER_KEY), 'zz' * 64, good[:-2]):
			with self.subTest(signature):
				self.server.manifest.pop('signature', None)
				if signature is not None:
					self.server.manifest['signature'] = signature
				self.server.requests = []
				with self.assertRaises(UpdateError):
					await self.updater(public_of(RELEASE_KEY)).check()
				self.assertEqual(self.server.requests, ['manifest.json'])

	async def test_a_changed_file_list_breaks_the_signature(self):
		self.server.manifest['signature'] = update.sign_manifest(self.server.manifest, RELEASE_KEY)
		self.server.manifest['files'][0]['sha256'] = '1' * 64

		with self.assertRaises(UpdateError):
			await self.updater(public_of(RELEASE_KEY)).check()

	async def test_up_to_date_needs_no_signature_check(self):
		updater = Updater('https://pc', 'v2', staging=self.dir + '/update', fetch=self.server.fetch,
			public_key=public_of(RELEASE_KEY))

		self.assertIsNone(await updater.check())


class ManifestSigningTests(unittest.TestCase):
	MANIFEST = {'version': 'abc', 'files': [
		{'path': 'lib/a.py', 'size': 3, 'sha256': 'a' * 64},
		{'path': 'main.py', 'size': 10, 'sha256': 'b' * 64},
	]}

	def test_manifest_text_is_the_version_then_one_line_per_file(self):
		self.assertEqual(update.manifest_text(self.MANIFEST),
			b'abc\nlib/a.py 3 ' + b'a' * 64 + b'\nmain.py 10 ' + b'b' * 64)

	def test_manifest_digest_ignores_the_signature_field(self):
		self.assertEqual(update.manifest_digest(dict(self.MANIFEST, signature='00' * 64)),
			hashlib.sha256(update.manifest_text(self.MANIFEST)).digest())

	def test_is_signed_needs_a_key_and_a_whole_signature(self):
		signed = dict(self.MANIFEST, signature=update.sign_manifest(self.MANIFEST, RELEASE_KEY))
		self.assertTrue(update.is_signed(signed, public_of(RELEASE_KEY)))
		for manifest, key in ((signed, None), (signed, b''), (self.MANIFEST, public_of(RELEASE_KEY)),
							  ({'signature': signed['signature']}, public_of(RELEASE_KEY)), (None, public_of(RELEASE_KEY))):
			with self.subTest(manifest=manifest, key=key):
				self.assertFalse(update.is_signed(manifest, key))


class VersionNumberTests(unittest.TestCase):
	def test_version_number_reads_the_number_before_the_build(self):
		self.assertEqual(update.version_number('1.2.3+abc.def'), (1, 2, 3))
		self.assertEqual(update.version_number('10.0.0'), (10, 0, 0))

	def test_version_number_is_zero_for_anything_malformed(self):
		for version in (None, '', 'abc+123', '1.2', '1.2.3.4', '1..3', '1.x.3', '1234567890.0.0', 5):
			with self.subTest(version):
				self.assertEqual(update.version_number(version), (0, 0, 0))

	def test_is_newer_compares_numbers_not_text(self):
		self.assertTrue(update.is_newer('1.10.0', '1.9.9'))
		self.assertFalse(update.is_newer('1.2.3+b', '1.2.3+a'))
		self.assertFalse(update.is_newer('0.9.0', '1.0.0'))
		self.assertTrue(update.is_newer('0.0.1', 'unnumbered'))


if __name__ == '__main__':
	unittest.main()
