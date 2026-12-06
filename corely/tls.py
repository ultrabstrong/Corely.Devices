import asyncio

TIMEOUT_MS = 15000
CHUNK_BYTES = 1024
CHUNK_TIMEOUT_MS = 10000


class TlsError(OSError):
	pass


class HttpStatusError(OSError):
	def __init__(self, url, status):
		super().__init__("{} answered {}".format(url, status))
		self.url = url
		self.status = status


class TrustedRoots:
	def __init__(self, folder, extra=None):
		self.folder = folder
		self.extra = extra
		self._context = None

	def files(self):
		import os
		try:
			names = sorted(os.listdir(self.folder))
		except OSError:
			names = []
		found = [self.folder + "/" + n for n in names if n.endswith(".der")]
		if self.extra:
			found.append(self.extra)
		return found

	def load(self):
		roots = []
		for path in self.files():
			try:
				with open(path, "rb") as f:
					data = f.read()
			except OSError:
				continue
			if data:
				roots.append(data)
		return roots

	def context(self):
		if self._context is None:
			roots = self.load()
			if not roots:
				raise TlsError("no trusted root certificates in " + self.folder)
			import ssl
			context = ssl.SSLContext(ssl.PROTOCOL_TLS_CLIENT)
			context.verify_mode = ssl.CERT_REQUIRED
			for root in roots:
				context.load_verify_locations(cadata=root)
			self._context = context
		return self._context


class VerifiedHttps:
	def __init__(self, roots, timeout_ms=TIMEOUT_MS):
		self.roots = roots
		self.timeout_ms = timeout_ms

	def _check(self, url):
		if not url.startswith("https://"):
			raise TlsError("refusing a request that is not HTTPS: " + url)
		return self.roots.context()

	async def __call__(self, method, url, data, headers):
		import aiohttp
		context = self._check(url)

		async def go():
			async with aiohttp.ClientSession() as session:
				async with session.request(method, url, data=data.decode() if data else None,
										   headers=headers, ssl=context) as response:
					return response.status, response.headers, await response.read()

		return await asyncio.wait_for_ms(go(), self.timeout_ms)

	async def fetch(self, url, sink, chunk_size=CHUNK_BYTES, timeout_ms=CHUNK_TIMEOUT_MS):
		import aiohttp
		context = self._check(url)
		async with aiohttp.ClientSession() as session:
			async with session.get(url, ssl=context) as response:
				if response.status != 200:
					raise HttpStatusError(url, response.status)
				chunked = hasattr(response, "chunk_size")
				while True:
					read = response.read(chunk_size) if chunked else response.content.read(chunk_size)
					data = await asyncio.wait_for_ms(read, timeout_ms)
					if not data:
						return
					sink(data)
