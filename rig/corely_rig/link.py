import asyncio
import json

from corely_rig.sealed import Offer

ANSWER_S = 10
LAST_ID = 255


class Dropped(Exception):
	pass


class Link:
	def __init__(self, write, piece_bytes, gone):
		self._write = write
		self._piece_bytes = piece_bytes
		self._buffer = b""
		self._lines = asyncio.Queue()
		self._id = 0
		self.sent = []
		self.gone = gone
		self.session = None
		self.hello = None

	def received(self, data):
		*lines, self._buffer = (self._buffer + bytes(data)).split(b"\n")
		for line in lines:
			self._lines.put_nowait(line)

	async def send_line(self, line, pieces=None):
		data = line + b"\n"
		self.sent.append(data)
		parts = [data[i:i + self._piece_bytes] for i in range(0, len(data), self._piece_bytes)]
		for part in parts[:pieces]:
			try:
				await self._write(part)
			except Exception as error:
				raise Dropped(str(error)) from error

	def line_for(self, op, **fields):
		self._id = self._id % LAST_ID + 1
		plain = json.dumps({"op": op, "id": self._id, **fields}, separators=(",", ":")).encode()
		return self.session.seal(plain) if self.session else plain

	async def next_answer(self, timeout=ANSWER_S):
		answer = asyncio.ensure_future(self._lines.get())
		gone = asyncio.ensure_future(self.gone.wait())
		try:
			done, _ = await asyncio.wait({answer, gone}, timeout=timeout, return_when=asyncio.FIRST_COMPLETED)
			if answer in done:
				line = answer.result()
				return json.loads(self.session.open(line) if self.session else line)
			raise Dropped("the link dropped") if done else TimeoutError("no answer")
		finally:
			answer.cancel()
			gone.cancel()

	async def ask(self, op, **fields):
		line = self.line_for(op, **fields)
		expected = self._id
		await self.send_line(line)
		answer = await self.next_answer()
		if answer.get("id") != expected or answer.get("op") != op:
			raise AssertionError("asked {} {}, heard {}".format(op, expected, answer))
		return answer

	async def seal(self, public_key=None):
		offer = Offer()
		self.hello = await self.ask("hello", share=offer.share)
		self.session = offer.accept(self.hello, public_key or self.hello["public_key"])
		return self.hello

	async def wait_dropped(self, timeout):
		await asyncio.wait_for(self.gone.wait(), timeout)
