#!/usr/bin/env bash
set -euo pipefail

cd "$(dirname "$0")/.."

case "${1:?usage: check_ports.sh esp_idf|pico_sdk}" in
    esp_idf)
        cd c/ports/esp_idf/build_check
        idf.py -B /tmp/corely-esp-idf set-target esp32c3
        idf.py -B /tmp/corely-esp-idf build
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
