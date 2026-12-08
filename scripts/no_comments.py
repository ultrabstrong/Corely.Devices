import argparse
import ast
import io
import json
import os
import re
import subprocess
import sys
import tokenize
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent

EXCLUDED = (
	"devicelink/.deps/",
	"devicelink/dist/",
	"micropython/dist/",
	"c/build/",
	"c/third_party/",
)

DIRECTIVES = (
	re.compile(r"^#!"),
)

C_LIKE = {".dart", ".kt", ".kts", ".swift", ".c", ".h", ".cs"}
HASH_LINES = {".yaml", ".yml", ".cmake"}
HASH_NAMES = {".gitignore", ".metadata", "CMakeLists.txt", "Dockerfile", ".clang-format", ".clang-tidy"}
MARKUP = {".xml", ".plist"}


def tracked_files(roots):
	listing = subprocess.run(
		["git", "ls-files", "-co", "--exclude-standard", "--", *roots],
		cwd=ROOT, capture_output=True, text=True, check=True,
	).stdout.splitlines()
	return [ROOT / name for name in listing if not name.startswith(EXCLUDED) and (ROOT / name).is_file()]


def kind_of(path):
	if path.name in HASH_NAMES:
		return "hash"
	suffix = path.suffix.lower()
	if suffix == ".py":
		return "python"
	if suffix in (".ps1", ".psm1"):
		return "powershell"
	if suffix in C_LIKE:
		return "c"
	if suffix in HASH_LINES:
		return "hash"
	if suffix in MARKUP:
		return "markup"
	return None


def read(path):
	with open(path, encoding="utf-8-sig", newline="") as f:
		return f.read()


def write(path, text, had_bom):
	with open(path, "w", encoding="utf-8-sig" if had_bom else "utf-8", newline="") as f:
		f.write(text)


def line_starts(text):
	starts = [0]
	for i, ch in enumerate(text):
		if ch == "\n":
			starts.append(i + 1)
	return starts


def offset(starts, row, col):
	return starts[row - 1] + col


def is_directive(text):
	return any(p.search(text) for p in DIRECTIVES)


def python_spans(text):
	starts = line_starts(text)
	spans, protected, docs = [], set(), []
	for tok in tokenize.generate_tokens(io.StringIO(text).readline):
		if tok.type == tokenize.COMMENT:
			if tok.start[0] == 1 and is_directive(tok.string):
				continue
			spans.append((offset(starts, *tok.start), offset(starts, *tok.end)))
		elif tok.type == tokenize.STRING and tok.end[0] > tok.start[0]:
			protected.update(range(tok.start[0] + 1, tok.end[0] + 1))
	tree = ast.parse(text)
	for node in ast.walk(tree):
		if isinstance(node, (ast.Module, ast.ClassDef, ast.FunctionDef, ast.AsyncFunctionDef)) and node.body:
			first = node.body[0]
			if isinstance(first, ast.Expr) and isinstance(first.value, ast.Constant) and isinstance(first.value.value, str):
				docs.append((node, first))
	replacements = []
	rows = text.splitlines(keepends=True)

	def chars(row, col):
		return offset(starts, row, len(rows[row - 1].encode("utf-8")[:col].decode("utf-8")))

	for node, doc in docs:
		start = chars(doc.lineno, doc.col_offset)
		end = chars(doc.end_lineno, doc.end_col_offset)
		protected.difference_update(range(doc.lineno + 1, doc.end_lineno + 1))
		if len(node.body) == 1:
			replacements.append((start, end, "pass"))
		else:
			spans.append((start, end))
	return spans, replacements, protected


def c_like_spans(text, triple_raw=False):
	spans, strings = [], []
	stack = [["code", 0]]
	i, n = 0, len(text)
	ident = re.compile(r"[A-Za-z0-9_$]")
	while i < n:
		ctx = stack[-1]
		ch = text[i]
		if ctx[0] == "code":
			if text.startswith("//", i):
				end = text.find("\n", i)
				end = n if end < 0 else end
				if end > i and text[end - 1] == "\r":
					end -= 1
				spans.append((i, end))
				i = end
			elif text.startswith("/*", i):
				depth, j = 1, i + 2
				while j < n and depth:
					if text.startswith("/*", j):
						depth, j = depth + 1, j + 2
					elif text.startswith("*/", j):
						depth, j = depth - 1, j + 2
					else:
						j += 1
				spans.append((i, j))
				i = j
			elif ch in "'\"":
				raw = i > 0 and text[i - 1] == "r" and (i < 2 or not ident.match(text[i - 2]))
				triple = text.startswith(ch * 3, i)
				if triple and triple_raw:
					raw = True
				stack.append(["str", ch * 3 if triple else ch, raw, i])
				i += 3 if triple else 1
			elif ch == "{":
				ctx[1] += 1
				i += 1
			elif ch == "}":
				if ctx[1] == 0 and len(stack) > 1:
					stack.pop()
				else:
					ctx[1] -= 1
				i += 1
			else:
				i += 1
		else:
			quote, raw = ctx[1], ctx[2]
			if not raw and ch == "\\":
				i += 2
			elif text.startswith(quote, i):
				stack.pop()
				strings.append((ctx[3], i + len(quote)))
				i += len(quote)
			elif len(quote) == 1 and ch == "\n":
				raise ValueError("unterminated string at offset %d" % ctx[3])
			elif not raw and ch == "$" and text.startswith("${", i):
				stack.append(["code", 0])
				i += 2
			else:
				i += 1
	if len(stack) != 1:
		raise ValueError("unbalanced code: %s" % stack[-1][0])
	return spans, protected_lines(text, strings)


def protected_lines(text, strings):
	starts = line_starts(text)
	lines = set()
	for start, end in strings:
		first = line_of(starts, start)
		last = line_of(starts, end)
		lines.update(range(first + 1, last + 1))
	return lines


def line_of(starts, pos):
	lo, hi = 0, len(starts) - 1
	while lo < hi:
		mid = (lo + hi + 1) // 2
		if starts[mid] <= pos:
			lo = mid
		else:
			hi = mid - 1
	return lo + 1


def hash_spans(text):
	spans = []
	pos = 0
	for line in text.splitlines(keepends=True):
		body = line.rstrip("\r\n")
		quote = None
		for k, ch in enumerate(body):
			if quote:
				if ch == quote:
					quote = None
			elif ch in "'\"":
				quote = ch
			elif ch == "#" and (k == 0 or body[k - 1] in " \t"):
				spans.append((pos + k, pos + len(body)))
				break
		pos += len(line)
	return spans, set()


def markup_spans(text):
	return [(m.start(), m.end()) for m in re.finditer(r"<!--.*?-->", text, re.S)], set()


POWERSHELL_TOKENS = r"""
$tokens = $null; $errors = $null
[void][System.Management.Automation.Language.Parser]::ParseFile($env:NO_COMMENTS_PATH, [ref]$tokens, [ref]$errors)
if ($errors.Count) { throw ($errors | Select-Object -First 1).Message }
$tokens | Where-Object { $_.Kind -in 'Comment', 'HereStringLiteral', 'HereStringExpandable', 'StringLiteral', 'StringExpandable' } |
	ForEach-Object { [pscustomobject]@{ kind = [string]$_.Kind; start = $_.Extent.StartOffset; end = $_.Extent.EndOffset; text = $_.Text } } |
	ConvertTo-Json -Compress -AsArray
"""


def powershell_spans(path, text):
	result = subprocess.run(
		["pwsh", "-NoProfile", "-NonInteractive", "-Command", POWERSHELL_TOKENS],
		capture_output=True, text=True, encoding="utf-8",
		env={**os.environ, "NO_COMMENTS_PATH": str(path)},
	)
	if result.returncode:
		raise ValueError(result.stderr.strip())
	tokens = json.loads(result.stdout or "[]")
	spans, strings = [], []
	for tok in tokens:
		if tok["kind"] == "Comment":
			if not (tok["start"] == 0 and is_directive(tok["text"])):
				spans.append((tok["start"], tok["end"]))
		else:
			strings.append((tok["start"], tok["end"]))
	return spans, protected_lines(text, strings)


def find(path, text):
	kind = kind_of(path)
	if kind == "python":
		return python_spans(text)
	if kind == "c":
		spans, protected = c_like_spans(text, triple_raw=path.suffix in (".kt", ".kts"))
	elif kind == "hash":
		spans, protected = hash_spans(text)
	elif kind == "markup":
		spans, protected = markup_spans(text)
	elif kind == "powershell":
		spans, protected = powershell_spans(path, text)
	else:
		return [], [], set()
	return spans, [], protected


def strip(text, spans, replacements, protected, opener):
	removed = [False] * len(text)
	for start, end in spans:
		for k in range(start, end):
			if text[k] not in "\r\n":
				removed[k] = True
	inserts = {}
	for start, end, value in replacements:
		for k in range(start, end):
			if text[k] not in "\r\n":
				removed[k] = True
		inserts[start] = value
	out = []
	pos = 0
	for number, line in enumerate(text.splitlines(keepends=True), start=1):
		body = line.rstrip("\r\n")
		ending = line[len(body):]
		touched = any(removed[pos:pos + len(body)])
		kept = "".join(inserts.get(pos + k, "") + (ch if not removed[pos + k] else "") for k, ch in enumerate(body))
		pos += len(line)
		if touched:
			if not kept.strip():
				continue
			kept = kept.rstrip()
		out.append((number in protected, kept, ending))
	return tidy(out, opener)


def tidy(lines, opener):
	result = []
	for i, (locked, body, ending) in enumerate(lines):
		blank = not body.strip() and not locked
		if blank:
			if not result:
				continue
			prev_locked, prev_body, _ = result[-1]
			if not prev_locked and (not prev_body.strip() or opener(prev_body)):
				continue
			following = next(((l, b) for l, b, _ in lines[i + 1:] if b.strip() or l), None)
			if following is None:
				continue
			if not following[0] and closes(following[1]):
				continue
		result.append((locked, body, ending))
	text = "".join(body + ending for _, body, ending in result)
	if text and not text.endswith("\n"):
		ending = "\r\n" if "\r\n" in text else "\n"
		text += ending
	return text


def closes(body):
	return body.strip()[:1] in ("}", ")", "]")


def python_opener(body):
	return body.rstrip().endswith(":")


def brace_opener(body):
	return body.rstrip().endswith(("{", "(", "["))


def no_opener(body):
	return False


def opener_for(path):
	kind = kind_of(path)
	if kind == "python":
		return python_opener
	if kind in ("c", "powershell"):
		return brace_opener
	return no_opener


def python_spacing(text):
	tree = ast.parse(text)
	lines = text.splitlines(keepends=True)
	ending = "\r\n" if "\r\n" in text else "\n"
	blocks = (ast.FunctionDef, ast.AsyncFunctionDef, ast.ClassDef)

	def first_line(node):
		return min([node.lineno] + [d.lineno for d in getattr(node, "decorator_list", [])])

	gaps = {}
	for prev, node in zip(tree.body, tree.body[1:]):
		if not (isinstance(prev, blocks) or isinstance(node, blocks)):
			continue
		between = range(prev.end_lineno, first_line(node) - 1)
		if all(not lines[k].strip() for k in between):
			gaps[prev.end_lineno] = (len(between), first_line(node) - 1)
	out = []
	k = 0
	while k < len(lines):
		out.append(lines[k])
		k += 1
		if k in gaps:
			out.extend([ending, ending])
			k = gaps[k][1]
	return "".join(out)


def python_unchanged(before, after):
	def normal(text):
		tree = ast.parse(text)
		for node in ast.walk(tree):
			if isinstance(node, (ast.Module, ast.ClassDef, ast.FunctionDef, ast.AsyncFunctionDef)) and node.body:
				first = node.body[0]
				if isinstance(first, ast.Expr) and isinstance(first.value, ast.Constant) and isinstance(first.value.value, str):
					node.body = node.body[1:] or [ast.Pass()]
		return ast.dump(tree, include_attributes=False)
	return normal(before) == normal(after)


def scan(roots):
	found = {}
	for path in tracked_files(roots):
		if kind_of(path) is None:
			continue
		text = read(path)
		spans, replacements, _ = find(path, text)
		if spans or replacements:
			found[path] = len(spans) + len(replacements)
	return found


def fix(roots):
	changed = []
	for path in tracked_files(roots):
		if kind_of(path) is None:
			continue
		raw = path.read_bytes()
		text = read(path)
		spans, replacements, protected = find(path, text)
		if not spans and not replacements:
			continue
		new = strip(text, spans, replacements, protected, opener_for(path))
		if kind_of(path) == "python":
			new = python_spacing(new)
			if not python_unchanged(text, new):
				raise ValueError("%s: stripping changed the code" % path.relative_to(ROOT))
		if new != text:
			write(path, new, raw.startswith(b"\xef\xbb\xbf"))
			changed.append(path)
	return changed


def main():
	parser = argparse.ArgumentParser(description="Find, or remove, every comment and docstring in the repository's code.")
	parser.add_argument("roots", nargs="*", default=["."], help="folders to check, relative to the repository root")
	parser.add_argument("--fix", action="store_true", help="remove them instead of listing them")
	parser.add_argument("--space", action="store_true", help="put two blank lines around every top level Python definition")
	args = parser.parse_args()
	if args.space:
		for path in tracked_files(args.roots):
			if kind_of(path) == "python":
				text = read(path)
				new = python_spacing(text)
				if new != text:
					write(path, new, path.read_bytes().startswith(b"\xef\xbb\xbf"))
					print("spaced", path.relative_to(ROOT).as_posix())
		return 0
	if args.fix:
		for path in fix(args.roots):
			print("stripped", path.relative_to(ROOT).as_posix())
		return 0
	found = scan(args.roots)
	for path, count in sorted(found.items()):
		print("%5d  %s" % (count, path.relative_to(ROOT).as_posix()))
	if found:
		print("%d comments in %d files" % (sum(found.values()), len(found)))
		return 1
	print("no comments")
	return 0


if __name__ == "__main__":
	sys.exit(main())
