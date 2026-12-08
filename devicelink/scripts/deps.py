import argparse
import json
import os
import shutil
import subprocess
import sys

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
DEPS = os.path.join(ROOT, '.deps')
PINS = os.path.join(ROOT, 'micropython', 'deps.json')


def pins():
	with open(PINS) as f:
		return json.load(f)


def origin(target):
	return subprocess.run(['git', '-C', target, 'remote', 'get-url', 'origin'],
		capture_output=True, text=True).stdout.strip()


def fetch(name, repository, tag, folder=DEPS):
	target = os.path.join(folder, name)
	if os.path.isdir(os.path.join(target, '.git')) and origin(target) != repository:
		shutil.rmtree(target)
	if os.path.isdir(os.path.join(target, '.git')):
		current = subprocess.run(['git', '-C', target, 'describe', '--tags', '--exact-match'],
			capture_output=True, text=True).stdout.strip()
		if current == tag:
			return target
		subprocess.run(['git', '-C', target, 'fetch', '--depth', '1', 'origin', 'tag', tag], check=True)
		subprocess.run(['git', '-C', target, 'checkout', '-q', tag], check=True)
		return target
	os.makedirs(folder, exist_ok=True)
	subprocess.run(['git', 'clone', '-q', '--depth', '1', '--branch', tag, repository, target], check=True)
	return target


def main():
	parser = argparse.ArgumentParser(description="Fetch the pinned MicroPython dependencies into .deps for the tests.")
	parser.parse_args()
	for pin in pins():
		print(os.path.join(fetch(pin['name'], pin['repository'], pin['tag']), pin['path']))


if __name__ == '__main__':
	sys.exit(main())
