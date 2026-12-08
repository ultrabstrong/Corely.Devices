import argparse
import json
import os
import sys

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
PACKAGE_JSON = os.path.join(ROOT, 'package.json')
REPO = 'github:ultrabstrong/Corely.Devices/micropython'

DEPS = [
	['logging', 'latest'],
	['aioble', 'latest'],
	['aiohttp', 'latest'],
]


def modules():
	folder = os.path.join(ROOT, 'corely')
	return sorted('corely/' + name for name in os.listdir(folder) if name.endswith('.py'))


def current_version():
	try:
		with open(PACKAGE_JSON) as f:
			return json.load(f)['version']
	except (OSError, ValueError, KeyError):
		return '0.0.0'


def build(version):
	return {
		'urls': [[path, f'{REPO}/{path}'] for path in modules()],
		'deps': DEPS,
		'version': version,
	}


def render(package):
	return json.dumps(package, indent=2) + '\n'


def main():
	parser = argparse.ArgumentParser(description="Write package.json from what is in corely/, or check that it is current.")
	parser.add_argument('--check', action='store_true', help="fail if package.json is out of date")
	args = parser.parse_args()

	expected = render(build(current_version()))
	if args.check:
		with open(PACKAGE_JSON) as f:
			if f.read() != expected:
				sys.exit("package.json does not list corely/ as it is. Run: python scripts/package.py")
		print("package.json is current.")
		return

	with open(PACKAGE_JSON, 'w', newline='\n') as f:
		f.write(expected)
	print(f"Wrote package.json: {len(modules())} modules, version {current_version()}")


if __name__ == '__main__':
	main()
