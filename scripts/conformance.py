import argparse
import json
import re
from pathlib import Path

PLAIN = set(range(0x20, 0x7F)) - {ord('"'), ord("\\"), ord("?")}


def literal(text):
    return '"%s"' % "".join(chr(byte) if byte in PLAIN else "\\%03o" % byte for byte in text.encode("utf-8"))


def part(name):
    return re.sub(r"[^A-Z0-9]+", "_", str(name).upper()).strip("_")


def scalar(value):
    if value is None:
        return "NULL"
    if isinstance(value, bool):
        return "true" if value else "false"
    if isinstance(value, (int, float)):
        return "(%s)" % value
    return literal(value)


def definitions(name, value):
    if isinstance(value, dict):
        yield "%s_JSON" % name, literal(json.dumps(value, separators=(",", ":"), ensure_ascii=False))
        for key, child in value.items():
            yield from definitions("%s_%s" % (name, part(key)), child)
    elif isinstance(value, list):
        yield "%s_COUNT" % name, "%dU" % len(value)
        yield "%s_EACH(X)" % name, " ".join("X(%d)" % i for i in range(len(value)))
        for i, child in enumerate(value):
            yield from definitions("%s_%d" % (name, i), child)
    else:
        yield name, scalar(value)


def header(cases):
    lines = ["#ifndef CONFORMANCE_H", "#define CONFORMANCE_H", "", "#include <stdbool.h>", "#include <stddef.h>", ""]
    seen = set()
    for section, value in cases.items():
        for name, text in definitions("CASE_%s" % part(section), value):
            if name in seen:
                raise SystemExit("two cases are both named %s" % name)
            seen.add(name)
            lines.append("#define %s %s" % (name, text))
    return "\n".join(lines + ["", "#endif", ""])


def main():
    parser = argparse.ArgumentParser(description="Turn the conformance cases into a C header of test vectors.")
    parser.add_argument("cases", type=Path)
    parser.add_argument("header", type=Path)
    args = parser.parse_args()
    cases = json.loads(args.cases.read_text(encoding="utf-8"))
    args.header.parent.mkdir(parents=True, exist_ok=True)
    args.header.write_text(header(cases), encoding="utf-8", newline="\n")


if __name__ == "__main__":
    main()
