#!/usr/bin/env bash
set -euo pipefail

cd "$(dirname "$0")/.."

case "${1:?usage: check_ports.sh esp_idf|pico_sdk}" in
    esp_idf)
        cd c/ports/esp_idf/qemu_test
        build=/tmp/corely-esp-idf
        certs="$build-certs"
        export QEMU_CERTS="$certs" QEMU_BUILD="$build"
        bash make_certs.sh "$certs"
        idf=(idf.py -B "$build" -D "SDKCONFIG=$build/sdkconfig"
            -D "SDKCONFIG_DEFAULTS=sdkconfig.defaults;$certs/sdkconfig.certs")
        "${idf[@]}" set-target esp32c3
        "${idf[@]}" build
        qemu=("$IDF_TOOLS_PATH"/tools/qemu-riscv32/*/qemu/bin)
        echo 'nameserver 127.0.0.1' > /etc/resolv.conf
        PATH="${qemu[0]}:$PATH" python -B -m unittest -v test_qemu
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
