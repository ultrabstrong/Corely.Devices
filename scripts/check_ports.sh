#!/usr/bin/env bash
set -euo pipefail

cd "$(dirname "$0")/.."

case "${1:?usage: check_ports.sh esp_idf|pico_sdk}" in
    esp_idf)
        cd c/ports/esp_idf/qemu_test
        build=/tmp/corely-esp-idf
        idf.py -B "$build" -D SDKCONFIG="$build/sdkconfig" set-target esp32c3
        idf.py -B "$build" -D SDKCONFIG="$build/sdkconfig" build
        qemu=("$IDF_TOOLS_PATH"/tools/qemu-riscv32/*/qemu/bin)
        PATH="${qemu[0]}:$PATH" QEMU_BUILD="$build" python -B -m unittest -v test_qemu
        ;;
    pico_sdk)
        cmake -S c/ports/pico_sdk/build_check -B /tmp/corely-pico-sdk -G Ninja
        cmake --build /tmp/corely-pico-sdk
        ;;
    *)
        echo "unknown port $1" >&2
        exit 1
        ;;
esac
