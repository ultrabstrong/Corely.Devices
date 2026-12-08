import ast
import os
import unittest

import harness

SOURCES = sorted(
	os.path.join(harness.PACKAGE_DIR, "devicelink", name)
	for name in os.listdir(os.path.join(harness.PACKAGE_DIR, "devicelink")) if name.endswith(".py"))

EXEMPT = {
	"run": "SetupMode.run: test_run_ends_at_done_and_answers_each_line and test_run_times_out_when_nobody_connects",
	"handle": "SetupProtocol.handle: test_handle_*",
	"commit": "test_commit_saves_what_was_staged_then_forgets_it",
	"discard": "test_discard_drops_what_was_staged",
	"line": "test_line_hands_a_message_to_the_protocol",
}


def public_names(path):
	with open(path, encoding="utf-8") as f:
		tree = ast.parse(f.read())
	found = []
	for node in tree.body:
		if isinstance(node, (ast.FunctionDef, ast.AsyncFunctionDef)) and not node.name.startswith("_"):
			found.append(node.name)
		elif isinstance(node, ast.ClassDef) and not node.name.startswith("_"):
			for item in node.body:
				if isinstance(item, (ast.FunctionDef, ast.AsyncFunctionDef)) and not item.name.startswith("_"):
					if any(isinstance(d, ast.Name) and d.id == "property" for d in item.decorator_list):
						continue
					found.append(item.name)
	return found


def test_names():
	names = set()
	for name in os.listdir(harness.TESTS_DIR):
		if name.startswith("test_") and name.endswith(".py"):
			with open(os.path.join(harness.TESTS_DIR, name), encoding="utf-8") as f:
				tree = ast.parse(f.read())
			for node in ast.walk(tree):
				if isinstance(node, ast.FunctionDef) and node.name.startswith("test_"):
					names.add(node.name)
	return names


class CoverageTests(unittest.TestCase):
	def test_every_public_function_has_a_test_or_a_reason(self):
		tests = test_names()
		missing = []
		for path in SOURCES:
			for name in public_names(path):
				if name in EXEMPT:
					continue
				if not any(t.startswith("test_" + name + "_") for t in tests):
					missing.append(os.path.basename(path) + " " + name)
		self.assertEqual(missing, [])

	def test_every_exemption_names_something_that_exists(self):
		names = {name for path in SOURCES for name in public_names(path)}
		self.assertEqual(sorted(set(EXEMPT) - names), [])


if __name__ == "__main__":
	unittest.main()
