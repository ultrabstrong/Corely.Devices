import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
LIBRARIES = {"c": "CORELY_CORE_FILES", "devicelink/c": "DL_FILES"}


def listed(library, variable):
    text = (ROOT / library / "sources.cmake").read_text(encoding="utf-8")
    block = text.split("set(%s" % variable, 1)[1].split(")", 1)[0]
    return {line.strip() for line in block.splitlines() if line.strip()}


def on_disk(library):
    source = ROOT / library / "src"
    return {path.relative_to(source).as_posix() for path in source.glob("*/*.c")}


def problems(library, variable):
    files, names = on_disk(library), listed(library, variable)
    for name in sorted(files - names):
        yield "%s/src/%s is not listed in %s/sources.cmake" % (library, name, library)
    for name in sorted(names - files):
        yield "%s/sources.cmake lists %s/src/%s, which does not exist" % (library, library, name)


def main():
    found = [problem for library, variable in LIBRARIES.items() for problem in problems(library, variable)]
    for problem in found:
        print(problem)
    if found:
        sys.exit("a sources.cmake does not match its src folder")
    print("Each sources.cmake lists every source.")


if __name__ == "__main__":
    main()
