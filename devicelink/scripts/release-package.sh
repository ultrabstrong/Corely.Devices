#!/usr/bin/env bash
set -euo pipefail

TAG="${1:?usage: release-package.sh <PackageId>-v<Version>}"

fail() {
  echo "$TAG: $1" >&2
  exit 1
}

case "$TAG" in
  *-v*) ;;
  *) fail "not <PackageId>-v<Version>" ;;
esac

id="${TAG%-v*}"
version="${TAG##*-v}"

[[ "$version" =~ ^[0-9]+\.[0-9]+\.[0-9]+(-[0-9A-Za-z.-]+)?$ ]] || fail "'$version' is not a version"

case "$id" in
  Corely.DeviceLink)
    kind="dotnet"
    csproj="Corely.DeviceLink/Corely.DeviceLink.csproj"
    current="$(sed -n 's:.*<Version>\(.*\)</Version>.*:\1:p' "$csproj" | head -1)"
    ;;
  Corely.DeviceLink.MicroPython)
    kind="micropython"
    csproj=""
    current="$(python -c 'import json; print(json.load(open("micropython/package.json"))["version"])')"
    ;;
  Corely.DeviceLink.Dart)
    kind="dart"
    csproj=""
    current="$(sed -n 's/^version: *\(.*\)$/\1/p' dart/pubspec.yaml | head -1)"
    ;;
  *) fail "'$id' is not a package this repository publishes" ;;
esac

[ "$current" = "$version" ] || fail "$id is at $current, not $version"

echo "Releasing $id $version ($kind)"
outputs="kind=$kind
version=$version
csproj=$csproj
pack_args=-p:IncludeSymbols=true -p:SymbolPackageFormat=snupkg"
if [ -n "${GITHUB_OUTPUT:-}" ]; then
  echo "$outputs" >> "$GITHUB_OUTPUT"
else
  echo "$outputs"
fi
