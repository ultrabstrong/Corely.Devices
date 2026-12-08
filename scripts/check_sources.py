import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
LIBRARY = ROOT / "c"


def listed():
    text = (LIBRARY / "sources.cmake").read_text(encoding="utf-8")
    block = text.split("set(CORELY_CORE_FILES", 1)[1].split(")", 1)[0]
    return {line.strip() for line in block.splitlines() if line.strip()}


def on_disk():
    return {path.relative_to(LIBRARY / "src").as_posix() for path in (LIBRARY / "src").glob("*/*.c")}


def main():
    missing = sorted(on_disk() - listed())
    stale = sorted(listed() - on_disk())
    for name in missing:
        print("c/src/%s is not listed in c/sources.cmake" % name)
    for name in stale:
        print("c/sources.cmake lists c/src/%s, which does not exist" % name)
    if missing or stale:
        sys.exit("c/sources.cmake does not match c/src")
    print("c/sources.cmake lists every source.")


if __name__ == "__main__":
    main()
