import argparse
import json
import os
import shutil
import subprocess
import sys
import tempfile
import zipfile

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
PACKAGE_DIR = os.path.join(ROOT, 'micropython')
SOURCE_DIR = os.path.join(PACKAGE_DIR, 'devicelink')
PACKAGE_JSON = os.path.join(PACKAGE_DIR, 'package.json')
DEPS_JSON = os.path.join(PACKAGE_DIR, 'deps.json')
DIST = os.path.join(ROOT, 'dist')
PACKAGE_ID = 'Corely.DeviceLink.MicroPython'
REPOSITORY = 'github:ultrabstrong/Corely.Devices/devicelink'


def version():
	with open(PACKAGE_JSON) as f:
		return json.load(f)['version']


def sources():
	return sorted(name for name in os.listdir(SOURCE_DIR) if name.endswith('.py'))


def mip_source(pin):
	owner_and_name = pin['repository'].removeprefix('https://github.com/').removesuffix('.git')
	return 'github:' + owner_and_name + '/' + pin['path']


def expected_package(current_version):
	with open(DEPS_JSON) as f:
		pins = json.load(f)
	deps = [[mip_source(pin), pin['tag']] for pin in pins]
	urls = [['devicelink/' + name, REPOSITORY + '/micropython/devicelink/' + name] for name in sources()]
	return {'urls': urls, 'deps': deps, 'version': current_version}


def write_package(path=PACKAGE_JSON):
	package = expected_package(version())
	with open(path, 'w', newline='\n') as f:
		json.dump(package, f, indent=2)
		f.write('\n')
	return package


def package_is_current(path=PACKAGE_JSON):
	with open(path) as f:
		return json.load(f) == expected_package(version())


def compile_all(out_dir):
	target = os.path.join(out_dir, 'devicelink')
	os.makedirs(target, exist_ok=True)
	failed = []
	for name in sources():
		result = subprocess.run(
			[sys.executable, '-m', 'mpy_cross', os.path.join(SOURCE_DIR, name), '-o',
				os.path.join(target, os.path.splitext(name)[0] + '.mpy')],
			capture_output=True, text=True)
		if result.returncode != 0:
			failed.append(result.stderr.strip() or name)
	if failed:
		sys.exit('mpy-cross failed:\n' + '\n'.join(failed))
	return target


def zip_folder(folder, archive, arcroot):
	with zipfile.ZipFile(archive, 'w', zipfile.ZIP_DEFLATED) as z:
		for name in sorted(os.listdir(folder)):
			z.write(os.path.join(folder, name), arcroot + '/' + name)


def build(dist=DIST):
	current = version()
	os.makedirs(dist, exist_ok=True)
	with tempfile.TemporaryDirectory() as work:
		compiled = compile_all(work)
		zip_folder(compiled, os.path.join(dist, '{}-{}-mpy.zip'.format(PACKAGE_ID, current)), 'devicelink')
	source = os.path.join(dist, '{}-{}-src.zip'.format(PACKAGE_ID, current))
	with zipfile.ZipFile(source, 'w', zipfile.ZIP_DEFLATED) as z:
		for name in sources():
			z.write(os.path.join(SOURCE_DIR, name), 'devicelink/' + name)
	shutil.copyfile(PACKAGE_JSON, os.path.join(dist, 'package.json'))
	return sorted(os.listdir(dist))


def main():
	parser = argparse.ArgumentParser(description="Compile, package and check the MicroPython package.")
	parser.add_argument('command', choices=['check', 'build', 'package', 'package-check'])
	args = parser.parse_args()
	if args.command == 'check':
		with tempfile.TemporaryDirectory() as work:
			compile_all(work)
		print('All {} modules compile with mpy-cross.'.format(len(sources())))
	elif args.command == 'build':
		print('\n'.join(build()))
	elif args.command == 'package':
		write_package()
		print('package.json written.')
	elif not package_is_current():
		sys.exit('micropython/package.json is out of date: run python scripts/micropython.py package')
	else:
		print('package.json is current.')


if __name__ == '__main__':
	main()
