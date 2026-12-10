import argparse
import asyncio
import importlib
import sys
import traceback

from corely_rig.bluetooth import Finder
from corely_rig.console import Console
from corely_rig.scenarios import ALL, QUICK, Rig

HEAP_DRIFT_BYTES = 2048
RASPBERRY_PI = 0x2E8A


async def attempt(rig, scenario):
	name = scenario.__name__
	try:
		await scenario(rig)
	except Exception:
		print("FAIL {}\n{}".format(name, traceback.format_exc()), flush=True)
		return False
	return True


async def soak(rig, cycles):
	failed = 0
	before = None
	for cycle in range(cycles):
		failed += not await attempt(rig, QUICK[cycle % len(QUICK)])
		if cycle % 50 == 49:
			heap = await asyncio.to_thread(rig.console.heap)
			before = before or heap
			print("cycle {}: {} failed, heap {}".format(cycle + 1, failed, heap), flush=True)
			if before - heap > HEAP_DRIFT_BYTES:
				print("FAIL the heap fell {} bytes".format(before - heap), flush=True)
				failed += 1
	return failed


async def run(args):
	module = importlib.import_module(args.product)
	known = {**ALL, **{scenario.__name__: scenario for scenario in getattr(module, "SCENARIOS", ())}}
	unknown = [name for name in args.scenarios if name not in known]
	if unknown:
		raise SystemExit("No scenario called {}: the rig has {}".format(", ".join(unknown), ", ".join(known)))
	console = Console(args.vendor)
	rig = Rig(Finder(args.prefix), console, module.public_key(), module.unlock)
	try:
		if args.soak:
			return await soak(rig, args.soak)
		failed = 0
		for name in args.scenarios or known:
			passed = await attempt(rig, known[name])
			print("{} {}".format("pass" if passed else "FAIL", name), flush=True)
			failed += not passed
		return failed
	finally:
		console.close()


def main():
	parser = argparse.ArgumentParser(description="Drive a board's Bluetooth link from this PC.")
	parser.add_argument("scenarios", nargs="*", help="every one if left out")
	parser.add_argument("--product", required=True, help="a module with public_key() and async unlock(link)")
	parser.add_argument("--prefix", required=True, help="how the board's advertised name starts")
	parser.add_argument("--vendor", type=lambda text: int(text, 0), default=RASPBERRY_PI, help="the console's USB vendor id")
	parser.add_argument("--soak", type=int, default=0, metavar="CYCLES", help="run the quick scenarios this many times")
	failed = asyncio.run(run(parser.parse_args()))
	print("{} failed".format(failed))
	sys.exit(1 if failed else 0)


if __name__ == "__main__":
	main()
