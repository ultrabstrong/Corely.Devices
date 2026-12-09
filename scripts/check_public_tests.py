import re
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent

HEADERS = ("c/include/corely", "devicelink/c/include/corely")
TESTS = ("c/tests", "devicelink/c/tests")
DECLARATION = re.compile(r"^(?!typedef\b)[A-Za-z_][^;#{}]*?\b((?:corely|dl)_[a-z0-9_]+)\s*\(", re.MULTILINE)


def public_functions():
    functions = {}
    for folder in HEADERS:
        for header in sorted((ROOT / folder).glob("*.h")):
            text = header.read_text(encoding="utf-8")
            for match in DECLARATION.finditer(text):
                functions.setdefault(match.group(1), header.relative_to(ROOT).as_posix())
    return functions


def test_text():
    parts = []
    for folder in TESTS:
        for path in sorted((ROOT / folder).glob("**/*.c")):
            parts.append(path.read_text(encoding="utf-8"))
    return "\n".join(parts)


def main():
    tests = test_text()
    missing = [(name, header) for name, header in sorted(public_functions().items())
               if not re.search(r"\b%s\s*\(" % re.escape(name), tests)]
    for name, header in missing:
        print("%s: %s has no test" % (header, name))
    if missing:
        sys.exit("%d public function(s) without a test" % len(missing))
    print("Every public function has a test.")


if __name__ == "__main__":
    main()
