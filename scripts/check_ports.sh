#!/usr/bin/env bash
set -euo pipefail

cd "$(dirname "$0")/.."

BOOTLOADER_MAX=57344

case "${1:?usage: check_ports.sh esp_idf|pico_sdk}" in
    esp_idf)
        cd c/ports/esp_idf/qemu_test
        export QEMU_CERTS=/tmp/corely-esp-idf-certs
        bash make_certs.sh "$QEMU_CERTS"

        build_for_qemu() {
            local idf=(idf.py -B "$1" -D "SDKCONFIG=$1/sdkconfig" -D "SDKCONFIG_DEFAULTS=$2")
            "${idf[@]}" set-target esp32c3
            "${idf[@]}" build
        }

        plain=/tmp/corely-esp-idf
        secured=/tmp/corely-esp-idf-secured
        settings="sdkconfig.defaults;$QEMU_CERTS/sdkconfig.certs"
        build_for_qemu "$plain" "$settings"
        build_for_qemu "$secured" "$settings;sdkconfig.secured;$QEMU_CERTS/sdkconfig.signing"

        bootloader="$(stat -c %s "$secured/bootloader/bootloader.bin")"
        if [ "$bootloader" -gt "$BOOTLOADER_MAX" ]; then
            echo "the secured bootloader is $bootloader bytes, over $BOOTLOADER_MAX" >&2
            exit 1
        fi

        idf.py -C ../build_check -B /tmp/corely-esp-idf-hardware -D SDKCONFIG=/tmp/corely-esp-idf-hardware/sdkconfig set-target esp32c3
        idf.py -C ../build_check -B /tmp/corely-esp-idf-hardware -D SDKCONFIG=/tmp/corely-esp-idf-hardware/sdkconfig build

        qemu=("$IDF_TOOLS_PATH"/tools/qemu-riscv32/*/qemu/bin)
        export PATH="${qemu[0]}:$PATH"
        echo 'nameserver 127.0.0.1' > /etc/resolv.conf
        QEMU_BUILD="$plain" python -B -m unittest -v test_qemu
        QEMU_BUILD="$secured" QEMU_SECURED=1 python -B -m unittest -v test_qemu test_secured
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
