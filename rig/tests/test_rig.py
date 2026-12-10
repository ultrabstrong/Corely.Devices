import asyncio
import base64
import json
import sys
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(ROOT / "rig"))

from corely_rig.link import Dropped, Link
from corely_rig.sealed import Offer, SealError, Session

CASES = json.loads((ROOT / "devicelink" / "conformance" / "cases.json").read_text(encoding="utf-8"))["sealed"]


def key(name):
	return base64.b64decode(CASES[name])


def accepted():
	offer = Offer(key("app_secret"))
	return offer, offer.accept(CASES["hello"]["answer_has"], CASES["device_public_key"])


class SealedTests(unittest.TestCase):
	def test_share_matches_the_case(self):
		self.assertEqual(Offer(key("app_secret")).share, CASES["hello"]["request"]["share"])

	def test_frames_match_the_cases(self):
		_, app = accepted()
		device = Session(key("device_key"), key("app_key"))
		for frame in CASES["frames"]:
			sender, receiver = (app, device) if frame["from"] == "app" else (device, app)
			plain = frame["plaintext"].encode()
			self.assertEqual(sender.seal(plain).decode(), frame["line"])
			self.assertEqual(receiver.open(frame["line"]), plain)

	def test_another_key_is_refused(self):
		answer = CASES["hello"]["answer_has"]
		with self.assertRaises(SealError):
			Offer().accept(answer, CASES["device_public_key"])

	def test_a_replay_is_refused(self):
		device = Session(key("device_key"), key("app_key"))
		line = next(frame["line"] for frame in CASES["frames"] if frame["from"] == "app")
		device.open(line)
		with self.assertRaises(SealError):
			device.open(line)


class LinkTests(unittest.IsolatedAsyncioTestCase):
	def setUp(self):
		self.written = []
		self.link = Link(self.write, 20, asyncio.Event())

	async def write(self, data):
		self.written.append(data)

	async def test_a_long_line_crosses_in_pieces(self):
		await self.link.send_line(b"a" * 45)
		self.assertEqual([len(part) for part in self.written], [20, 20, 6])

	async def test_every_line_sent_is_kept(self):
		await self.link.send_line(b"one")
		await self.link.send_line(b"two", pieces=0)
		self.assertEqual(self.link.sent, [b"one\n", b"two\n"])

	async def test_an_answer_in_pieces_is_put_together(self):
		self.link.received(b'{"op":"status",')
		self.link.received(b'"id":1}\n')
		self.assertEqual(await self.link.ask("status"), {"op": "status", "id": 1})

	async def test_an_answer_to_another_message_fails(self):
		self.link.received(b'{"op":"status","id":9}\n')
		with self.assertRaises(AssertionError):
			await self.link.ask("status")

	async def test_a_dropped_link_is_dropped(self):
		self.link.gone.set()
		with self.assertRaises(Dropped):
			await self.link.next_answer()

	async def test_silence_times_out(self):
		with self.assertRaises(TimeoutError):
			await self.link.next_answer(timeout=0)


if __name__ == "__main__":
	unittest.main()
