import asyncio
import unittest

import harness

import aioble
from corely.action import Action
from aioble.server import BaseCharacteristic
from corely.ble_peripheral import BleUartPeripheral, MAX_CHUNK, MAX_QUEUED_BYTES, guard_irq


class FlagAction(Action):
	def __init__(self):
		self.is_on = False

	def on(self):
		self.is_on = True

	def off(self):
		self.is_on = False


class BleUartPeripheralTests(unittest.IsolatedAsyncioTestCase):
	def setUp(self):
		aioble.reset()
		self.advertising = FlagAction()
		self.connected = FlagAction()
		self.received = []
		self.peripheral = BleUartPeripheral(
			name='PicoTest',
			on_write=self.received.append,
			advertising_action=self.advertising,
			connected_action=self.connected,
		)

	async def test_registers_one_service(self):
		self.assertEqual(len(aioble.registered_services), 1)

	async def test_advertises_with_name_and_service(self):
		aioble.next_connection = aioble.Connection()
		task = asyncio.create_task(self.peripheral.run())
		await asyncio.sleep_ms(50)
		task.cancel()

		self.assertEqual(aioble.advertise_calls[0]['name'], 'PicoTest')
		self.assertEqual(len(aioble.advertise_calls[0]['services']), 1)

	async def test_stopped_advertising_is_not_an_error(self):
		aioble.next_connection = None

		task = asyncio.create_task(self.peripheral.run())
		await asyncio.sleep_ms(50)

		self.assertTrue(task.done())
		self.assertIsNone(task.exception())
		self.assertFalse(self.advertising.is_on)

	async def test_connection_switches_actions(self):
		connection = aioble.Connection()
		aioble.next_connection = connection

		task = asyncio.create_task(self.peripheral.run())
		await asyncio.sleep_ms(50)

		self.assertFalse(self.advertising.is_on)
		self.assertTrue(self.connected.is_on)
		self.assertTrue(self.peripheral.is_connected)

		task.cancel()

	async def test_disconnect_turns_connected_action_off(self):
		connection = aioble.Connection()
		aioble.next_connection = connection

		task = asyncio.create_task(self.peripheral.run())
		await asyncio.sleep_ms(50)

		aioble.next_connection = None
		connection.drop()
		await asyncio.sleep_ms(50)

		self.assertFalse(self.connected.is_on)
		self.assertFalse(self.peripheral.is_connected)
		task.cancel()

	async def test_write_reaches_the_callback(self):
		connection = aioble.Connection()
		aioble.next_connection = connection

		task = asyncio.create_task(self.peripheral.run())
		await asyncio.sleep_ms(50)

		self.peripheral._rx.client_writes(connection, b'hello')
		await asyncio.sleep_ms(50)

		self.assertEqual(self.received, [b'hello'])
		task.cancel()

	async def connect(self):
		connection = aioble.Connection()
		aioble.next_connection = connection
		task = asyncio.create_task(self.peripheral.run())
		await asyncio.sleep_ms(50)
		return connection, task

	async def test_send_indicates_to_the_connection_in_order(self):
		_, task = await self.connect()

		self.assertTrue(self.peripheral.send(b'pong'))
		self.peripheral.send('ping')
		await asyncio.sleep_ms(20)

		self.assertEqual(self.peripheral._tx.indicated, [b'pong', b'ping'])
		self.assertFalse(self.peripheral._tx.can_read)
		self.assertFalse(self.peripheral._tx.can_notify)
		task.cancel()

	async def test_send_is_ignored_when_not_connected(self):
		self.assertFalse(self.peripheral.send(b'nobody there'))

		self.assertEqual(self.peripheral._tx.indicated, [])

	async def test_writes_can_carry_a_wifi_password(self):
		self.assertEqual(self.peripheral._rx.max_len, 128)

	async def test_a_long_reply_is_split_to_fit_the_mtu_and_never_past_244_bytes(self):
		connection, task = await self.connect()

		self.peripheral.send("x" * 45)
		connection.mtu = 103
		self.peripheral.send("y" * 150)
		connection.mtu = 517
		self.peripheral.send("z" * 300)
		await asyncio.sleep_ms(50)

		self.assertEqual([len(v) for v in self.peripheral._tx.indicated], [20, 20, 5, 100, 50, MAX_CHUNK, 300 - MAX_CHUNK])
		task.cancel()

	async def test_a_failed_indication_drops_the_rest_and_ends_the_connection(self):
		connection, task = await self.connect()
		self.peripheral._tx.indicate_fails = 1

		self.peripheral.send("a" * 50)
		await asyncio.sleep_ms(50)

		self.assertEqual(self.peripheral._tx.indicated, [])
		self.assertEqual(connection.disconnect_calls, 1)
		self.assertEqual(self.peripheral.stalls, 1)
		task.cancel()

	async def test_two_stalls_in_a_row_report_a_stuck_stack(self):
		stuck = []
		self.peripheral.on_stuck = stuck.append
		_, task = await self.connect()
		self.peripheral._tx.indicate_fails = 1
		self.peripheral.send(b'one')
		await asyncio.sleep_ms(30)
		task.cancel()
		self.assertEqual(stuck, [])

		_, task = await self.connect()
		self.peripheral._tx.indicate_fails = 1
		self.peripheral.send(b'two')
		await asyncio.sleep_ms(30)

		self.assertEqual(len(stuck), 1)
		task.cancel()

	async def test_a_sent_chunk_clears_the_stall_count(self):
		_, task = await self.connect()
		self.peripheral.stalls = 1

		self.peripheral.send(b'fine')
		await asyncio.sleep_ms(20)

		self.assertEqual(self.peripheral.stalls, 0)
		task.cancel()

	async def test_a_reply_past_the_queue_limit_ends_the_connection(self):
		connection, task = await self.connect()
		self.peripheral._tx.indicate_hangs = True

		self.assertTrue(self.peripheral.send(b'x' * (MAX_QUEUED_BYTES - 10)))
		self.assertFalse(self.peripheral.send(b'y' * 20))
		await asyncio.sleep_ms(20)

		self.assertEqual(connection.disconnect_calls, 1)
		task.cancel()

	async def test_writes_from_an_earlier_connection_are_ignored(self):
		connection, task = await self.connect()

		self.peripheral._rx.client_writes(aioble.Connection(), b'stale')
		self.peripheral._rx.client_writes(connection, b'fresh')
		await asyncio.sleep_ms(30)

		self.assertEqual(self.received, [b'fresh'])
		task.cancel()

	async def test_a_new_connection_starts_with_nothing_queued(self):
		connection, task = await self.connect()
		self.peripheral._tx.indicate_hangs = True
		self.peripheral.send(b'left over')
		BaseCharacteristic._capture_queue.append(('old', b'write', None))
		aioble.next_connection = aioble.Connection()
		connection.drop()
		await asyncio.sleep_ms(30)

		self.assertEqual(self.peripheral._outgoing, [])
		self.assertEqual(len(BaseCharacteristic._capture_queue), 0)
		task.cancel()

	async def test_disconnect_drops_the_central(self):
		connection = aioble.Connection()
		aioble.next_connection = connection
		task = asyncio.create_task(self.peripheral.run())
		await asyncio.sleep_ms(50)

		aioble.next_connection = None
		self.peripheral.disconnect()
		await asyncio.sleep_ms(50)

		self.assertEqual(connection.disconnect_calls, 1)
		self.assertFalse(self.peripheral.is_connected)
		task.cancel()


class LineTests(unittest.IsolatedAsyncioTestCase):
	async def asyncSetUp(self):
		aioble.reset()
		self.lines = []
		self.peripheral = BleUartPeripheral(name='PicoTest', on_line=self.lines.append, line_pause_ms=60)
		self.connection = aioble.Connection()
		aioble.next_connection = self.connection
		self.task = asyncio.create_task(self.peripheral.run())
		await asyncio.sleep_ms(30)

	async def asyncTearDown(self):
		self.task.cancel()

	async def write(self, data):
		self.peripheral._rx.client_writes(self.connection, data)
		await asyncio.sleep_ms(20)

	async def test_a_line_split_across_writes_arrives_whole(self):
		await self.write(b'pass correct-hor')
		await self.write(b'se-battery\r\n')

		self.assertEqual(self.lines, ['pass correct-horse-battery'])

	async def test_several_lines_in_one_write(self):
		await self.write(b'ssid home\npass secret\n')

		self.assertEqual(self.lines, ['ssid home', 'pass secret'])

	async def test_a_pause_waits_while_writes_are_still_queued(self):
		await self.write(b'half')
		BaseCharacteristic._capture_queue.append((self.connection, b'more', None))
		await asyncio.sleep_ms(150)
		self.assertEqual(self.lines, [])
		BaseCharacteristic._capture_queue.clear()

	async def test_a_pause_ends_a_line_with_no_newline(self):
		await self.write(b'help')
		self.assertEqual(self.lines, [])

		await asyncio.sleep_ms(150)

		self.assertEqual(self.lines, ['help'])


class NoPauseTests(unittest.IsolatedAsyncioTestCase):
	async def asyncSetUp(self):
		aioble.reset()
		self.lines = []
		self.peripheral = BleUartPeripheral(name='PicoTest', on_line=self.lines.append, line_pause_ms=None)
		self.connection = aioble.Connection()
		aioble.next_connection = self.connection
		self.task = asyncio.create_task(self.peripheral.run())
		await asyncio.sleep_ms(30)

	async def asyncTearDown(self):
		self.task.cancel()

	async def write(self, data):
		self.peripheral._rx.client_writes(self.connection, data)
		await asyncio.sleep_ms(20)

	async def test_without_a_pause_only_a_newline_ends_a_line(self):
		await self.write(b'half a li')
		await asyncio.sleep_ms(250)
		self.assertEqual(self.lines, [])

		await self.write(b'ne\n')

		self.assertEqual(self.lines, ['half a line'])


class LongLineTests(unittest.IsolatedAsyncioTestCase):
	async def asyncSetUp(self):
		aioble.reset()
		self.lines = []
		self.peripheral = BleUartPeripheral(
			name='PicoTest', on_line=self.lines.append, line_pause_ms=None, max_line_bytes=8)
		self.connection = aioble.Connection()
		aioble.next_connection = self.connection
		self.task = asyncio.create_task(self.peripheral.run())
		await asyncio.sleep_ms(30)

	async def asyncTearDown(self):
		self.task.cancel()

	async def write(self, data):
		self.peripheral._rx.client_writes(self.connection, data)
		await asyncio.sleep_ms(20)

	async def test_a_line_past_the_limit_is_cut_and_ends_at_its_newline(self):
		await self.write(b'0123456')
		await self.write(b'789abc')
		await self.write(b'defgh')
		self.assertEqual(self.lines, [])
		self.assertEqual(len(self.peripheral._pending), 8)

		await self.write(b'ij\nnext\n')

		self.assertEqual(self.lines, ['01234567', 'next'])

	async def test_a_long_line_in_one_write_is_cut(self):
		await self.write(b'0123456789\nok\n')

		self.assertEqual(self.lines, ['01234567', 'ok'])

	async def test_a_line_at_the_limit_is_whole(self):
		await self.write(b'0123')
		await self.write(b'4567\n')

		self.assertEqual(self.lines, ['01234567'])

	async def test_writes_that_never_end_a_line_hold_no_more_than_the_limit(self):
		for _ in range(50):
			await self.write(b'xxxxxxxxxx')

		self.assertEqual(len(self.peripheral._pending), 8)
		self.assertEqual(self.lines, [])

	async def test_a_new_connection_forgets_a_cut_line(self):
		await self.write(b'0123456789')
		self.peripheral._fresh()

		await self.write(b'ok\n')

		self.assertEqual(self.lines, ['ok'])


class LongLinePauseTests(unittest.IsolatedAsyncioTestCase):
	async def asyncSetUp(self):
		aioble.reset()
		self.lines = []
		self.peripheral = BleUartPeripheral(
			name='PicoTest', on_line=self.lines.append, line_pause_ms=60, max_line_bytes=8)
		self.connection = aioble.Connection()
		aioble.next_connection = self.connection
		self.task = asyncio.create_task(self.peripheral.run())
		await asyncio.sleep_ms(30)

	async def asyncTearDown(self):
		self.task.cancel()

	async def test_a_pause_ends_a_cut_line(self):
		self.peripheral._rx.client_writes(self.connection, b'0123456789')
		await asyncio.sleep_ms(200)
		self.peripheral._rx.client_writes(self.connection, b'ok\n')
		await asyncio.sleep_ms(20)

		self.assertEqual(self.lines, ['01234567', 'ok'])


class GuardIrqTests(unittest.TestCase):
	def test_an_exception_in_the_handler_is_reported_not_raised(self):
		import aioble.core as core
		errors = []

		guarded = guard_irq(errors.append)

		self.assertIs(core.ble.handler, guarded)
		self.assertEqual(guarded(7, None), 7)
		self.assertIsNone(guarded('boom', None))
		self.assertIsInstance(errors[0], MemoryError)


if __name__ == '__main__':
	unittest.main()
