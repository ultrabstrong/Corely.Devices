#!/usr/bin/env bash
set -euo pipefail

folder="${1:?usage: make_certs.sh <folder>}"
mkdir -p "$folder"
cd "$folder"

new_key=(-newkey ec -pkeyopt ec_paramgen_curve:prime256v1 -nodes)

for root in pinned public stranger; do
    openssl req -x509 "${new_key[@]}" -days 3650 -subj "/CN=$root root" \
        -addext "keyUsage=critical,keyCertSign" -keyout "$root.key" -out "$root.pem"
    openssl req "${new_key[@]}" -subj "/CN=device.test" -keyout "$root-host.key" -out "$root-host.csr"
    openssl x509 -req -in "$root-host.csr" -CA "$root.pem" -CAkey "$root.key" -days 3650 \
        -extfile <(printf 'subjectAltName=DNS:device.test\n') -out "$root-host.pem"
done

for signer in working backup stranger; do
    openssl genrsa -traditional -out "$signer-signing.pem" 3072
done

printf 'CONFIG_SECURE_BOOT_SIGNING_KEY="%s/working-signing.pem"\n' "$PWD" > sdkconfig.signing
printf 'CONFIG_MBEDTLS_CUSTOM_CERTIFICATE_BUNDLE_PATH="%s/public.pem"\n' "$PWD" > sdkconfig.certs
