import asyncio
import os
import sys
import time

_TESTS_DIR = os.path.dirname(os.path.abspath(__file__))
_ROOT_DIR = os.path.dirname(_TESTS_DIR)
_STUBS_DIR = os.path.join(_TESTS_DIR, 'stubs')

for path in (_STUBS_DIR, _ROOT_DIR):
	if path not in sys.path:
		sys.path.insert(0, path)


def _ticks_ms():
	return int(time.monotonic() * 1000)


def _ticks_diff(a, b):
	return a - b


def _ticks_add(ticks, delta):
	return ticks + delta


async def _sleep_ms(ms):
	await asyncio.sleep(ms / 1000)


async def _wait_for_ms(awaitable, timeout_ms):
	return await asyncio.wait_for(awaitable, timeout_ms / 1000)


if not hasattr(time, 'ticks_ms'):
	time.ticks_ms = _ticks_ms
	time.ticks_diff = _ticks_diff
	time.ticks_add = _ticks_add
	time.sleep_us = lambda us: time.sleep(us / 1_000_000)
	time.sleep_ms = lambda ms: time.sleep(ms / 1000)

import gc
if not hasattr(gc, 'mem_free'):
	gc.mem_free = lambda: 400000
	gc.mem_alloc = lambda: 50000

if not hasattr(asyncio, 'sleep_ms'):
	asyncio.sleep_ms = _sleep_ms
	asyncio.wait_for_ms = _wait_for_ms
