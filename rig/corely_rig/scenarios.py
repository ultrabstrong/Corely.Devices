import asyncio
import json
import os
import time

from bleak.exc import BleakError

from corely_rig.bluetooth import LISTENING, Phone
from corely_rig.link import Dropped

DROP_S = 10
BACK_S = 10
STALL_S = 40
PAD_BYTES = 470


class Rig:
	def __init__(self, finder, console, key, unlock):
		self.finder = finder
		self.console = console
		self._key = key
		self._unlock = unlock

	def phone(self):
		return Phone(self.finder, LISTENING)

	async def open(self, link):
		await link.seal(self._key)
		await self._unlock(link)


async def wait_dropped(link):
	await link.wait_dropped(DROP_S)


async def _sends_until_dropped(link, line):
	try:
		await link.send_line(line)
	except Dropped:
		pass
	await wait_dropped(link)


async def answers(rig):
	async with rig.phone() as link:
		await rig.open(link)
		for op in ("status", "log", "hello"):
			assert (await link.ask(op))["ok"]
		assert (await link.ask("done"))["ok"]


async def sizes(rig):
	async with rig.phone() as link:
		await rig.open(link)
		for size in (1, 100, 200, 300, PAD_BYTES):
			assert (await link.ask("status", pad="x" * size))["ok"]
		assert (await link.ask("log", lines=60))["ok"]


async def long_answer(rig):
	async with rig.phone() as link:
		await rig.open(link)
		began = time.monotonic()
		answer = await link.ask("log", lines=60)
		assert answer["ok"]
		print("an answer of {} bytes, sealed, took {:.2f} s".format(len(json.dumps(answer)), time.monotonic() - began), flush=True)


async def vanishes(rig):
	async with rig.phone() as link:
		await rig.open(link)


async def vanishes_mid_request(rig):
	async with rig.phone() as link:
		await rig.open(link)
		await link.send_line(link.line_for("status", pad="x" * PAD_BYTES), pieces=1)


async def vanishes_mid_answer(rig):
	async with rig.phone() as link:
		await rig.open(link)
		await link.send_line(link.line_for("log", lines=60))


async def tampered(rig):
	async with rig.phone() as link:
		await rig.open(link)
		line = bytearray(link.line_for("status"))
		line[20] = ord("A") if line[20] != ord("A") else ord("B")
		await _sends_until_dropped(link, bytes(line))


async def replayed(rig):
	async with rig.phone() as link:
		await rig.open(link)
		line = link.line_for("status")
		await link.send_line(line)
		await link.next_answer()
		await _sends_until_dropped(link, line)


async def reordered(rig):
	async with rig.phone() as link:
		await rig.open(link)
		first, second = link.line_for("status"), link.line_for("status")
		await link.send_line(second)
		await link.next_answer()
		await _sends_until_dropped(link, first)


async def unsealed(rig):
	async with rig.phone() as link:
		await rig.open(link)
		await _sends_until_dropped(link, b'{"op":"status"}')


async def garbled(rig):
	async with rig.phone() as link:
		await rig.open(link)
		await _sends_until_dropped(link, os.urandom(200).replace(b"\n", b"x"))


async def one_phone(rig):
	async with rig.phone() as link:
		await rig.open(link)
		found = await rig.finder.find(timeout=8)
		assert found is None, "the board advertises while a phone is connected"
		assert (await link.ask("status"))["ok"]


async def bonding(rig):
	phone = rig.phone()
	async with phone as link:
		try:
			assert await phone.client.pair() is not True, "the board bonded"
		except BleakError:
			pass
	await answers(rig)


async def reconnects(rig):
	await vanishes(rig)
	began = time.monotonic()
	found = await rig.finder.find(LISTENING, BACK_S)
	assert found, "the board did not advertise again within {} s".format(BACK_S)
	print("advertised again after {:.1f} s".format(time.monotonic() - began), flush=True)


async def _comes_back(rig, key, pattern, timeout):
	since = len(rig.console.lines)
	async with rig.phone() as link:
		await rig.open(link)
		rig.console.press(key)
		await link.wait_dropped(timeout)
	await asyncio.to_thread(rig.console.wait_for, pattern, since, timeout)
	await answers(rig)


async def resets_mid_session(rig):
	await _comes_back(rig, "k", r"boot \d+", STALL_S)


async def stalls_mid_session(rig):
	await _comes_back(rig, "h", r"boot \d+", STALL_S)


QUICK = (answers, sizes, vanishes, vanishes_mid_request, vanishes_mid_answer, tampered, replayed, reordered,
	unsealed, garbled, reconnects)
SLOW = (long_answer, one_phone, bonding, resets_mid_session, stalls_mid_session)
ALL = {scenario.__name__: scenario for scenario in QUICK + SLOW}
