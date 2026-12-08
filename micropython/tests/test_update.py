import asyncio
import hashlib
import json
import os
import shutil
import tempfile
import unittest

import harness

from corely import update
from corely.update import Updater, UpdateError


def entry(path, data):
	return {'path': path, 'size': len(data), 'sha256': hashlib.sha256(data).hexdigest()}


class FakeServer:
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


class FakeSlot:
	def __init__(self, size, corrupt=False, fail=None):
		self.size = size
		self.flash = bytearray(b"\xff" * size)
		self.writes = []
		self.reads = 0
		self.corrupt = corrupt
		self.fail = fail

	def write(self, offset, block):
		if self.fail == "write":
			raise OSError(5)
		if offset % len(block) or offset + len(block) > self.size:
			raise ValueError("unaligned or outside the slot")
		self.writes.append((offset, len(block)))
		self.flash[offset:offset + len(block)] = block

	def read(self, offset, buffer):
		if self.fail == "read":
			raise OSError(5)
		if offset + len(buffer) > self.size:
			raise ValueError("outside the slot")
		self.reads += 1
		buffer[:] = self.flash[offset:offset + len(buffer)]
		if self.corrupt and offset == 0:
			buffer[0] ^= 1


class ImageUpdateTests(unittest.IsolatedAsyncioTestCase):
	def image(self, length=10000):
		return bytes((i * 7) % 251 for i in range(length))

	def updater(self, server):
		return Updater('http://pc:8000', 'v1', fetch=server.fetch)

	async def test_download_image_streams_the_image_into_the_slot_in_aligned_blocks(self):
		image = self.image()
		server = FakeServer({'firmware.bin': image})
		slot = FakeSlot(16384)
		await self.updater(server).download_image(server.manifest, slot)
		self.assertEqual(bytes(slot.flash[:len(image)]), image)
		self.assertEqual(slot.writes, [(0, 4096), (4096, 4096), (8192, 4096)])
		self.assertEqual(bytes(slot.flash[len(image):12288]), b'\xff' * (12288 - len(image)))

	async def test_download_image_refuses_an_image_bigger_than_the_slot_before_fetching(self):
		server = FakeServer({'firmware.bin': self.image(20000)})
		slot = FakeSlot(16384)
		with self.assertRaises(UpdateError):
			await self.updater(server).download_image(server.manifest, slot)
		self.assertEqual(slot.writes, [])
		self.assertNotIn('firmware.bin', server.requests)

	async def test_download_image_refuses_an_image_whose_last_padded_block_overruns_the_slot(self):
		server = FakeServer({'firmware.bin': self.image(9000)})
		slot = FakeSlot(10000)
		with self.assertRaises(UpdateError):
			await self.updater(server).download_image(server.manifest, slot)
		self.assertNotIn('firmware.bin', server.requests)

	async def test_download_image_refuses_an_empty_image(self):
		server = FakeServer({'firmware.bin': b''})
		slot = FakeSlot(16384)
		with self.assertRaises(UpdateError):
			await self.updater(server).download_image(server.manifest, slot)
		self.assertEqual(slot.writes, [])

	async def test_download_image_turns_slot_failures_into_update_errors_naming_the_slot(self):
		for fail in ('write', 'read'):
			with self.subTest(fail):
				server = FakeServer({'firmware.bin': self.image()})
				with self.assertRaises(UpdateError) as caught:
					await self.updater(server).download_image(server.manifest, FakeSlot(16384, fail=fail))
				self.assertIn('slot', str(caught.exception))

	async def test_download_image_lets_other_tasks_run_while_it_reads_back(self):
		server = FakeServer({'firmware.bin': self.image(40000)})
		ticks = [0]
		running = [True]

		async def other():
			while running[0]:
				ticks[0] += 1
				await asyncio.sleep(0)

		task = asyncio.ensure_future(other())
		await self.updater(server).download_image(server.manifest, FakeSlot(65536))
		running[0] = False
		await task
		self.assertGreaterEqual(ticks[0], 10)

	async def test_download_image_refuses_a_release_of_more_than_one_file(self):
		server = FakeServer({'a.bin': b'1', 'b.bin': b'2'})
		with self.assertRaises(UpdateError):
			await self.updater(server).download_image(server.manifest, FakeSlot(4096))

	async def test_download_image_refuses_an_image_that_does_not_match_the_manifest(self):
		server = FakeServer({'firmware.bin': self.image()})
		server.files['firmware.bin'] = self.image(9000)
		with self.assertRaises(UpdateError):
			await self.updater(server).download_image(server.manifest, FakeSlot(16384))

	async def test_download_image_refuses_an_image_longer_than_the_manifest_says(self):
		server = FakeServer({'firmware.bin': self.image()})
		server.files['firmware.bin'] = self.image(12000)
		slot = FakeSlot(16384)
		with self.assertRaises(UpdateError):
			await self.updater(server).download_image(server.manifest, slot)
		self.assertTrue(all(offset + length <= 12288 for offset, length in slot.writes))
		self.assertNotEqual(bytes(slot.flash[8192:12000]), self.image(12000)[8192:12000])

	async def test_download_image_refuses_a_slot_that_does_not_read_back_as_written(self):
		server = FakeServer({'firmware.bin': self.image()})
		with self.assertRaises(UpdateError):
			await self.updater(server).download_image(server.manifest, FakeSlot(16384, corrupt=True))

	def test_image_digest_hashes_only_the_image_length(self):
		slot = FakeSlot(8192)
		slot.flash[:5] = b'hello'
		self.assertEqual(update.image_digest(slot, 5), hashlib.sha256(b'hello').hexdigest())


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
		self.server = FakeServer({'main.py': b'print("v2")\n'}, version='1.1.0')

	def tearDown(self):
		shutil.rmtree(self.dir)

	def updater(self, public_key, current='1.0.0'):
		return Updater('https://pc', current, staging=self.dir + '/update', fetch=self.server.fetch,
			free_bytes=lambda: 10 ** 6, public_key=public_key)

	async def test_a_signed_manifest_is_offered(self):
		self.server.manifest['signature'] = update.sign_manifest(self.server.manifest, RELEASE_KEY)

		manifest = await self.updater(public_of(RELEASE_KEY)).check()

		self.assertEqual(manifest['version'], '1.1.0')

	async def test_the_public_key_may_be_hex(self):
		self.server.manifest['signature'] = update.sign_manifest(self.server.manifest, RELEASE_KEY)

		manifest = await self.updater(public_of(RELEASE_KEY).hex()).check()

		self.assertEqual(manifest['version'], '1.1.0')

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

	async def test_an_older_or_unnumbered_release_is_refused_even_when_signed(self):
		for version, current in (('1.0.0', '1.1.0'), ('1.1.0+b', '1.1.0+a'), ('nightly', '1.0.0'), ('0.9.9', '1.0.0')):
			with self.subTest(version=version, current=current):
				self.server.manifest['version'] = version
				self.server.manifest['signature'] = update.sign_manifest(self.server.manifest, RELEASE_KEY)
				self.server.requests = []
				with self.assertRaises(UpdateError):
					await self.updater(public_of(RELEASE_KEY), current=current).check()
				self.assertEqual(self.server.requests, ['manifest.json'])

	async def test_an_unnumbered_board_takes_a_numbered_release(self):
		self.server.manifest['signature'] = update.sign_manifest(self.server.manifest, RELEASE_KEY)

		manifest = await self.updater(public_of(RELEASE_KEY), current='abc1234+3f9c1a').check()

		self.assertEqual(manifest['version'], '1.1.0')

	async def test_up_to_date_needs_no_signature_check(self):
		updater = Updater('https://pc', '1.1.0', staging=self.dir + '/update', fetch=self.server.fetch,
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


class CanonicalManifestTests(unittest.TestCase):
	GOOD = {'version': '1.0.0+abc', 'files': [{'path': 'lib/a.py', 'size': 3, 'sha256': 'a' * 64}]}

	def changed(self, **entry):
		manifest = json.loads(json.dumps(self.GOOD))
		version = entry.pop('version', None)
		if version is not None:
			manifest['version'] = version
		manifest['files'][0].update(entry)
		return manifest

	def test_a_plain_manifest_passes(self):
		update.check_manifest(self.GOOD)

	def test_spaces_and_control_characters_are_refused_in_versions_and_paths(self):
		for bad in ('1.0.0 extra', '1.0.0\nlib/b.py 1 ' + 'a' * 64, '1.0\t0', '1.0.0\x00', '1.0.0\x7f', '1.0.0\x85', '1.0.0\u00a0', ''):
			for manifest in (self.changed(version=bad), self.changed(path='lib/' + bad if bad else '')):
				with self.subTest(manifest=manifest):
					with self.assertRaises(UpdateError):
						update.check_manifest(manifest)
					self.assertFalse(update.is_signed(dict(manifest, signature='00' * 64), public_of(RELEASE_KEY)))
					with self.assertRaises(UpdateError):
						update.sign_manifest(manifest, RELEASE_KEY)

	def test_a_hash_must_be_64_lowercase_hex_characters(self):
		for bad in ('A' * 64, 'a' * 63, 'a' * 65, 'g' * 64, ' ' + 'a' * 63, 64):
			with self.subTest(bad):
				with self.assertRaises(UpdateError):
					update.check_manifest(self.changed(sha256=bad))

	def test_a_size_must_be_a_non_negative_int(self):
		for bad in (True, False, -1, '3', 3.0, None):
			with self.subTest(bad):
				with self.assertRaises(UpdateError):
					update.check_manifest(self.changed(size=bad))
		update.check_manifest(self.changed(size=0))

	def test_files_must_be_a_list(self):
		with self.assertRaises(UpdateError):
			update.check_manifest({'version': '1.0.0', 'files': {'a': 1}})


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
