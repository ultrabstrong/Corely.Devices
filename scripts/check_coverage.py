import argparse
import subprocess
import sys
from pathlib import Path

MINIMUM = 90.0


def merge(build):
    profiles = sorted(str(path) for path in (build / "profiles").glob("*.profraw"))
    if not profiles:
        sys.exit("no coverage profiles in %s; run the tests first" % build)
    merged = build / "coverage.profdata"
    subprocess.run(["llvm-profdata", "merge", "-sparse", *profiles, "-o", str(merged)], check=True)
    return merged


def report(build, merged, sources):
    binaries = sorted(str(path) for path in (build / "tests").glob("test_*") if path.is_file())
    objects = [binaries[0]] + [arg for binary in binaries[1:] for arg in ("-object", binary)]
    output = subprocess.run(
        ["llvm-cov", "report", "-instr-profile", str(merged), *objects, *sources],
        capture_output=True, text=True, check=True).stdout
    print(output)
    total = [line for line in output.splitlines() if line.startswith("TOTAL")]
    if not total:
        sys.exit("llvm-cov printed no total")
    return float(total[0].split()[-4].rstrip("%"))


def main():
    parser = argparse.ArgumentParser(description="Fail when line coverage of the core is under the floor.")
    parser.add_argument("build", type=Path)
    parser.add_argument("sources", nargs="+")
    args = parser.parse_args()
    lines = report(args.build, merge(args.build), args.sources)
    if lines < MINIMUM:
        sys.exit("line coverage %.1f%% is under %.0f%%" % (lines, MINIMUM))
    print("Line coverage %.1f%%, at least %.0f%%." % (lines, MINIMUM))


if __name__ == "__main__":
    main()
