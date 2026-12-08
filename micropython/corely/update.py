import asyncio
import json
import os

try:
	import hashlib
except ImportError:
	import uhashlib as hashlib

READY = "READY"
MANIFEST = "manifest.json"


class UpdateError(Exception):
	pass


def join(root, path):
	root = root.rstrip("/")
	return root + "/" + path if root else "/" + path


def make_dirs(path):
	built = []
	for part in path.split("/")[:-1]:
		built.append(part)
		folder = "/".join(built)
		if folder:
			try:
				os.mkdir(folder)
			except OSError:
				pass


def remove_tree(path):
	try:
		mode = os.stat(path)[0]
	except OSError:
		return
	if mode & 0x4000:
		for entry in os.listdir(path):
			remove_tree(path + "/" + entry)
		os.rmdir(path)
	else:
		os.remove(path)


def check_manifest(manifest):
	try:
		version = manifest["version"]
		files = manifest["files"]
		if not isinstance(files, list):
			raise ValueError("files is not a list")
		for entry in files:
			path = entry["path"]
			if not _plain(path):
				raise ValueError("unsafe path {!r}".format(path))
			if type(entry["size"]) is not int or entry["size"] < 0:
				raise ValueError("bad size for " + path)
			if not _sha256_hex(entry["sha256"]):
				raise ValueError("bad hash for " + path)
			if path.startswith("/") or ".." in path.split("/"):
				raise ValueError("unsafe path " + path)
	except (KeyError, TypeError, ValueError) as e:
		raise UpdateError("bad manifest: {}".format(e))
	if not _plain(version):
		raise UpdateError("bad manifest: no version, or one with spaces or control characters")


def _plain(text):
	if not isinstance(text, str) or not text:
		return False
	for c in text:
		code = ord(c)
		if c.isspace() or code < 32 or 127 <= code < 160:
			return False
	return True


def _sha256_hex(text):
	return isinstance(text, str) and len(text) == 64 and all(c in "0123456789abcdef" for c in text)


async def http_fetch(url, sink, chunk_size=1024, timeout_ms=10000):
	import aiohttp
	async with aiohttp.ClientSession() as session:
		async with session.get(url) as response:
			if response.status != 200:
				raise UpdateError("{} answered {}".format(url, response.status))
			chunked = hasattr(response, "chunk_size")
			while True:
				if chunked:
					read = response.read(chunk_size)
				else:
					read = response.content.read(chunk_size)
				data = await asyncio.wait_for_ms(read, timeout_ms)
				if not data:
					return
				sink(data)


def _hex(digest):
	return "".join("{:02x}".format(b) for b in digest)


def manifest_text(manifest):
	lines = [manifest["version"]]
	for entry in manifest["files"]:
		lines.append("{} {} {}".format(entry["path"], entry["size"], entry["sha256"]))
	return "\n".join(lines).encode()


def manifest_digest(manifest):
	return hashlib.sha256(manifest_text(manifest)).digest()


def _key_bytes(key):
	import binascii
	return binascii.unhexlify(key) if isinstance(key, str) else bytes(key)


def sign_manifest(manifest, private_key, provider=None):
	import binascii
	from corely.signature import Ed25519SignatureProvider
	check_manifest(manifest)
	provider = provider or Ed25519SignatureProvider()
	signature = provider.sign(manifest_digest(manifest), _key_bytes(private_key))
	return binascii.hexlify(signature).decode()


def is_signed(manifest, public_key, provider=None):
	import binascii
	from corely.signature import Ed25519SignatureProvider
	signature = manifest.get("signature") if isinstance(manifest, dict) else None
	if not public_key or not isinstance(signature, str) or len(signature) != 128:
		return False
	try:
		check_manifest(manifest)
	except UpdateError:
		return False
	try:
		provider = provider or Ed25519SignatureProvider()
		return provider.verify(manifest_digest(manifest), binascii.unhexlify(signature), _key_bytes(public_key))
	except (ValueError, KeyError, TypeError):
		return False


def version_number(version):
	if not isinstance(version, str):
		return (0, 0, 0)
	parts = version.split("+", 1)[0].split(".")
	if len(parts) != 3 or not all(p and p.isdigit() and len(p) <= 9 for p in parts):
		return (0, 0, 0)
	return tuple(int(p) for p in parts)


def is_newer(version, than):
	return version_number(version) > version_number(than)


def image_digest(slot, size, block_size=4096):
	digest = hashlib.sha256()
	block = bytearray(block_size)
	for offset in range(0, size, block_size):
		_read_block(slot, offset, block, size, digest)
	return _hex(digest.digest())


async def _image_digest_yielding(slot, size, block_size):
	digest = hashlib.sha256()
	block = bytearray(block_size)
	for offset in range(0, size, block_size):
		_read_block(slot, offset, block, size, digest)
		await asyncio.sleep_ms(0)
	return _hex(digest.digest())


def _read_block(slot, offset, block, size, digest):
	slot.read(offset, block)
	take = min(len(block), size - offset)
	digest.update(block if take == len(block) else block[:take])


class Updater:
	def __init__(self, url, current_version, staging="/update", fetch=None,
				 free_bytes=None, margin_bytes=32768, public_key=None):
		self.url = url.rstrip("/")
		self.current_version = current_version
		self.staging = staging.rstrip("/")
		self.fetch = fetch or http_fetch
		self.free_bytes = free_bytes or self._statvfs_free
		self.margin_bytes = margin_bytes
		self.public_key = public_key

	def _statvfs_free(self):
		stat = os.statvfs(self.staging.rsplit("/", 1)[0] or "/")
		return stat[0] * stat[3]

	async def check(self):
		chunks = []
		try:
			await self.fetch(self.url + "/" + MANIFEST, chunks.append)
			manifest = json.loads(b"".join(chunks))
		except UpdateError:
			raise
		except (OSError, ValueError, asyncio.TimeoutError) as e:
			raise UpdateError("cannot fetch the manifest: {}".format(e))
		check_manifest(manifest)
		if manifest["version"] == self.current_version:
			return None
		if self.public_key is not None:
			if not is_newer(manifest["version"], self.current_version):
				raise UpdateError("{} is not newer than {}".format(manifest["version"], self.current_version))
			signed = is_signed(manifest, self.public_key)
			import gc
			gc.collect()
			if not signed:
				raise UpdateError("the manifest for {} is not signed by the release key".format(manifest["version"]))
		return manifest

	async def download(self, manifest, progress=None):
		check_manifest(manifest)
		files = manifest["files"]
		remove_tree(self.staging)
		needed = sum(int(f["size"]) for f in files) + self.margin_bytes
		free = self.free_bytes()
		if free < needed:
			raise UpdateError("needs {}KB, {}KB free".format(needed // 1024, free // 1024))
		try:
			for done, entry in enumerate(files):
				await self._download_file(entry)
				if progress:
					progress(done + 1, len(files))
		except BaseException:
			remove_tree(self.staging)
			raise

	async def _download_file(self, entry):
		path = join(self.staging, entry["path"])
		make_dirs(path)
		digest = hashlib.sha256()
		size = [0]
		with open(path, "wb") as f:
			def sink(data):
				f.write(data)
				digest.update(data)
				size[0] += len(data)
			try:
				await self.fetch(self.url + "/" + entry["path"], sink)
			except UpdateError:
				raise
			except (OSError, ValueError, asyncio.TimeoutError) as e:
				raise UpdateError("cannot fetch {}: {}".format(entry["path"], e))
		if size[0] != int(entry["size"]) or _hex(digest.digest()) != entry["sha256"]:
			raise UpdateError("{} does not match the manifest".format(entry["path"]))

	async def download_image(self, manifest, slot, block_size=4096):
		check_manifest(manifest)
		files = manifest["files"]
		if len(files) != 1:
			raise UpdateError("an image release has exactly one file")
		entry = files[0]
		size = int(entry["size"])
		if size == 0:
			raise UpdateError("{} is empty".format(entry["path"]))
		padded = (size + block_size - 1) // block_size * block_size
		if padded > slot.size:
			raise UpdateError("{} is {}KB; the slot holds {}KB".format(entry["path"], padded // 1024, slot.size // 1024))
		block = bytearray(block_size)
		view = memoryview(block)
		digest = hashlib.sha256()
		state = [0, 0]

		def flush():
			for i in range(state[0], block_size):
				block[i] = 0xFF
			try:
				slot.write(state[1], block)
			except (OSError, ValueError) as e:
				raise UpdateError("cannot write the slot at offset {}: {}".format(state[1], e))
			state[1] += block_size
			state[0] = 0

		def sink(data):
			if state[1] + state[0] + len(data) > size:
				raise UpdateError("{} is longer than the manifest says".format(entry["path"]))
			digest.update(data)
			data = memoryview(data)
			while len(data):
				take = min(len(data), block_size - state[0])
				view[state[0]:state[0] + take] = data[:take]
				state[0] += take
				data = data[take:]
				if state[0] == block_size:
					flush()

		try:
			await self.fetch(self.url + "/" + entry["path"], sink)
		except UpdateError:
			raise
		except (OSError, ValueError, asyncio.TimeoutError) as e:
			raise UpdateError("cannot fetch {}: {}".format(entry["path"], e))
		written = state[1] + state[0]
		if state[0]:
			flush()
		if written != size or _hex(digest.digest()) != entry["sha256"]:
			raise UpdateError("{} does not match the manifest".format(entry["path"]))
		try:
			read_back = await _image_digest_yielding(slot, size, block_size)
		except (OSError, ValueError) as e:
			raise UpdateError("cannot read the slot back: {}".format(e))
		if read_back != entry["sha256"]:
			raise UpdateError("{} did not read back from the slot as written".format(entry["path"]))

	def stage(self, manifest):
		with open(join(self.staging, MANIFEST), "w") as f:
			json.dump(manifest, f)
		with open(join(self.staging, READY), "w") as f:
			f.write(manifest["version"])
