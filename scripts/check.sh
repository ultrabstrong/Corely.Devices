#!/usr/bin/env bash
set -euo pipefail

cd "$(dirname "$0")/.."

build=c/build/host
mapfile -t ours < <(find c/include c/port c/ports c/src c/tests c/fuzz devicelink/c -not -path "*/build/*" -name '*.[ch]' | sort)
mapfile -t core < <(find c/src devicelink/c/src -name '*.c' | sort)

echo "== layout"
clang-format --dry-run --Werror "${ours[@]}"

echo "== source list"
python3 scripts/check_sources.py

echo "== layers"
python3 scripts/check_layers.py

echo "== banned functions in source"
python3 scripts/check_banned.py

echo "== build with sanitizers and coverage"
rm -rf "$build"
CC=clang cmake -S c -B "$build" -G Ninja -DCORELY_TESTS=ON -DCORELY_SANITIZE=ON -DCORELY_COVERAGE=ON
cmake --build "$build"

echo "== clang-tidy"
clang-tidy --quiet -p "$build" "${core[@]}"

echo "== cppcheck"
cppcheck --enable=warning,style,performance,portability --error-exitcode=1 --std=c11 \
    -I c/include -I devicelink/c/include -I c/third_party/jsmn --quiet c/src devicelink/c/src

echo "== tests"
ctest --test-dir "$build" --output-on-failure

echo "== json against Python"
LLVM_PROFILE_FILE="$build/json_accepts.profraw" python3 scripts/json_differential.py "$build/tests/json_accepts"

echo "== coverage"
python3 scripts/check_coverage.py "$build" c/src devicelink/c/src

echo "== banned functions in the archive"
python3 scripts/check_banned.py "$build/libcorely_core.a" "$build/devicelink/libcorely_devicelink.a"

echo "== every public function tested"
python3 scripts/check_public_tests.py

echo "== fuzzing"
fuzz_build=c/build/fuzz
mapfile -t targets < <(find c/fuzz devicelink/c/fuzz -maxdepth 1 -name '*.c' 2>/dev/null | sort)
if [ ${#targets[@]} -eq 0 ]; then
    echo "no fuzz targets yet"
else
    rm -rf "$fuzz_build"
    CC=clang cmake -S c -B "$fuzz_build" -G Ninja -DCORELY_FUZZ=ON
    cmake --build "$fuzz_build"
    fuzz_one() {
        local name found
        name="$(basename "$1" .c)"
        found="$fuzz_build/corpus/$name"
        mkdir -p "$found"
        if ! "$fuzz_build/fuzz/fuzz_$name" -max_total_time=60 -artifact_prefix="$fuzz_build/$name-" \
            "$found" "$(dirname "$1")/corpus/$name" >"$fuzz_build/$name.log" 2>&1; then
            cat "$fuzz_build/$name.log"
            echo "fuzzing $name failed"
            return 1
        fi
        echo "$name: $(tail -n 1 "$fuzz_build/$name.log")"
    }
    export -f fuzz_one
    export fuzz_build
    printf '%s\0' "${targets[@]}" | xargs -0 -n 1 -P 3 bash -c 'fuzz_one "$1"' fuzz
fi

echo "All checks passed."
