import asyncio
import json
import os
import sys
import time

TESTS_DIR = os.path.dirname(os.path.abspath(__file__))
PACKAGE_DIR = os.path.dirname(TESTS_DIR)
ROOT_DIR = os.path.dirname(PACKAGE_DIR)
CASES = os.path.join(ROOT_DIR, "conformance", "cases.json")
with open(os.path.join(PACKAGE_DIR, "deps.json")) as pins:
	CORELY_PIN = next(pin for pin in json.load(pins) if pin["name"] == "Corely.MicroPython")
CORELY_DIR = os.environ.get("CORELY_MICROPYTHON") or os.path.join(ROOT_DIR, ".deps", CORELY_PIN["name"], CORELY_PIN["path"])

if not os.path.isdir(os.path.join(CORELY_DIR, "corely")):
	raise SystemExit("Corely.MicroPython is missing at " + CORELY_DIR + ": run python scripts/deps.py")

for path in (os.path.join(CORELY_DIR, "tests", "stubs"), CORELY_DIR, PACKAGE_DIR):
	if path not in sys.path:
		sys.path.insert(0, path)


def cases():
	with open(CASES) as f:
		return json.load(f)


async def _sleep_ms(ms):
	await asyncio.sleep(ms / 1000)


async def _wait_for_ms(awaitable, timeout_ms):
	return await asyncio.wait_for(awaitable, timeout_ms / 1000)


if not hasattr(time, "ticks_ms"):
	time.ticks_ms = lambda: int(time.monotonic() * 1000)
	time.ticks_diff = lambda a, b: a - b

if not hasattr(asyncio, "sleep_ms"):
	asyncio.sleep_ms = _sleep_ms
	asyncio.wait_for_ms = _wait_for_ms
