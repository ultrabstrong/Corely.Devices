import asyncio
import unittest

import harness

from corely.action import TaskAction

WORK_MS = 5
SETTLE_MS = 80


class CountingAction(TaskAction):
	def __init__(self):
		super().__init__()
		self.iterations = 0
		self.cleanups = 0

	async def run(self):
		while True:
			self.iterations += 1
			await asyncio.sleep_ms(WORK_MS)

	def cleanup(self):
		self.cleanups += 1


class FinishingAction(TaskAction):
	def __init__(self):
		super().__init__()
		self.finished = False
		self.cleanups = 0

	async def run(self):
		await asyncio.sleep_ms(WORK_MS)
		self.finished = True

	def cleanup(self):
		self.cleanups += 1


class TaskActionTests(unittest.IsolatedAsyncioTestCase):
	async def test_on_starts_work(self):
		action = CountingAction()
		self.assertFalse(action.is_on)

		action.on()
		self.assertTrue(action.is_on)
		await asyncio.sleep_ms(SETTLE_MS)

		self.assertGreater(action.iterations, 1)

	async def test_off_stops_work_and_cleans_up(self):
		action = CountingAction()
		action.on()
		await asyncio.sleep_ms(SETTLE_MS)

		action.off()
		self.assertFalse(action.is_on)
		self.assertEqual(action.cleanups, 1)

		stopped_at = action.iterations
		await asyncio.sleep_ms(SETTLE_MS)
		self.assertEqual(action.iterations, stopped_at)

	async def test_on_twice_starts_one_task(self):
		action = CountingAction()
		action.on()
		action.on()
		await asyncio.sleep_ms(SETTLE_MS)
		first_run = action.iterations

		action.off()
		await asyncio.sleep_ms(SETTLE_MS)

		self.assertEqual(action.iterations, first_run)

	async def test_off_is_safe_to_call_twice(self):
		action = CountingAction()
		action.on()
		await asyncio.sleep_ms(SETTLE_MS)

		action.off()
		action.off()

		self.assertFalse(action.is_on)

	async def test_restart_keeps_only_the_new_task(self):
		action = CountingAction()
		action.on()
		await asyncio.sleep_ms(SETTLE_MS)

		action.off()
		action.on()
		await asyncio.sleep_ms(SETTLE_MS)

		self.assertTrue(action.is_on)
		running = action.iterations
		await asyncio.sleep_ms(SETTLE_MS)
		self.assertGreater(action.iterations, running)

	async def test_cleanup_runs_when_work_ends_on_its_own(self):
		action = FinishingAction()
		action.on()
		await asyncio.sleep_ms(SETTLE_MS)

		self.assertTrue(action.finished)
		self.assertEqual(action.cleanups, 1)
		self.assertFalse(action.is_on)


if __name__ == '__main__':
	unittest.main()
