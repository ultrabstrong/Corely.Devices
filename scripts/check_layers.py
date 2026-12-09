import re
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent

CORE_SYSTEM = {"stdint.h", "stdbool.h", "stddef.h", "string.h", "limits.h"}
FORMATTING_FILES = {
    "c/src/fmt/fmt.c": {"stdarg.h", "stdio.h"},
    "c/include/corely/fmt.h": {"stdarg.h"},
    "c/src/log/log.c": {"stdarg.h"},
}
CORE_ROOTS = ("c/src/", "c/include/", "c/port/include/", "devicelink/c/src/", "devicelink/c/include/")
PORT_ROOT = "c/ports/"
INCLUDE = re.compile(r'^\s*#\s*include\s*([<"])([^>"]+)[>"]', re.MULTILINE)


def third_party_headers():
    folder = ROOT / "c" / "third_party"
    if not folder.is_dir():
        return set()
    return {path.name for path in folder.rglob("*.h")}


def sources():
    for path in sorted(ROOT.glob("**/*.[ch]")):
        relative = path.relative_to(ROOT).as_posix()
        if "/build/" in relative or "/third_party/" in relative:
            continue
        yield relative, path.read_text(encoding="utf-8")


def core_problem(relative, kind, name, vendored):
    if kind == '"' and "/" not in name and (ROOT / relative).parent.joinpath(name).is_file():
        return None
    if kind == "<":
        allowed = CORE_SYSTEM | FORMATTING_FILES.get(relative, set())
        if name not in allowed:
            return "the core may not include <%s>" % name
        return None
    if name.startswith("corely/") or name in vendored:
        return None
    return 'the core may include only corely/ and third party headers, not "%s"' % name


def port_problem(relative, name):
    if name.startswith("bw/"):
        return 'a port may not include the application header "%s"' % name
    platform = relative[len(PORT_ROOT):].split("/", 1)[0]
    if name.startswith("ports/") and not name.startswith("ports/%s/" % platform):
        return 'a port may not include another port\'s header "%s"' % name
    return None


def problems():
    vendored = third_party_headers()
    found = []
    for relative, text in sources():
        for match in INCLUDE.finditer(text):
            kind, name = match.group(1), match.group(2)
            if relative.startswith(CORE_ROOTS):
                problem = core_problem(relative, kind, name, vendored)
            elif relative.startswith(PORT_ROOT):
                problem = port_problem(relative, name)
            else:
                problem = None
            if problem:
                line = text.count("\n", 0, match.start()) + 1
                found.append("%s:%d: %s" % (relative, line, problem))
    return found


def main():
    found = problems()
    for problem in found:
        print(problem)
    if found:
        sys.exit("%d include(s) break the layer rules" % len(found))
    print("Every include keeps to its layer.")


if __name__ == "__main__":
    main()
