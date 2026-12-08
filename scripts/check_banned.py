import argparse
import re
import subprocess
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent

ALLOCATION = ("malloc", "calloc", "realloc", "free")
UNSAFE_TEXT = ("strcpy", "strncpy", "strcat", "strncat", "sprintf", "vsprintf", "strtok", "atoi",
               "atol", "atof", "gets")
FORMATTING_FILES = {"c/src/fmt/fmt.c"}
STRING_FUNCTIONS = ("strlen", "strnlen", "strcmp", "strncmp", "strchr", "strrchr", "strstr", "strspn",
                    "strcspn", "strpbrk", "strdup", "strndup", "strcoll", "strxfrm", "strerror")
CORE_ROOTS = ("c/src/", "c/include/", "devicelink/c/src/", "devicelink/c/include/")
CALL = re.compile(r"\b([A-Za-z_][A-Za-z0-9_]*)\s*\(")


def core_sources():
    for path in sorted(ROOT.glob("**/*.[ch]")):
        relative = path.relative_to(ROOT).as_posix()
        if relative.startswith(CORE_ROOTS):
            yield relative, path.read_text(encoding="utf-8")


def source_problems():
    found = []
    for relative, text in core_sources():
        for match in CALL.finditer(text):
            name = match.group(1)
            if name in ALLOCATION or name in UNSAFE_TEXT:
                reason = "is banned"
            elif name in STRING_FUNCTIONS:
                reason = "is a string.h function; the core uses the mem functions only"
            elif name in ("snprintf", "vsnprintf") and relative not in FORMATTING_FILES:
                reason = "is used only through corely_fmt"
            else:
                continue
            line = text.count("\n", 0, match.start()) + 1
            found.append("%s:%d: %s %s" % (relative, line, name, reason))
    return found


def archive_problems(archives):
    found = []
    for archive in archives:
        listing = subprocess.run(["nm", "--undefined-only", "--format=just-symbols", archive],
                                 capture_output=True, text=True, check=True).stdout.split()
        for symbol in sorted(set(listing) & set(ALLOCATION)):
            found.append("%s: has an undefined reference to %s" % (archive, symbol))
    return found


def main():
    parser = argparse.ArgumentParser(description="Fail on allocation or unsafe text functions in the core.")
    parser.add_argument("archives", nargs="*", help="built core archives to check with nm")
    args = parser.parse_args()
    found = source_problems() + archive_problems(args.archives)
    for problem in found:
        print(problem)
    if found:
        sys.exit("%d banned use(s)" % len(found))
    print("No allocation or unsafe text functions in the core.")


if __name__ == "__main__":
    main()
