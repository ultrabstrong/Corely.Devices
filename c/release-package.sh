#!/usr/bin/env bash
set -euo pipefail

TAG="${1:?usage: release-package.sh Corely.Devices.C-v<Version>}"

fail() {
  echo "$TAG: $1" >&2
  exit 1
}

id="${TAG%-v*}"
version="${TAG##*-v}"

[ "$id" = "Corely.Devices.C" ] || fail "'$id' is not Corely.Devices.C"
[[ "$version" =~ ^[0-9]+\.[0-9]+\.[0-9]+(-[0-9A-Za-z.-]+)?$ ]] || fail "'$version' is not a version"

current="$(tr -d '[:space:]' < "$(dirname "$0")/VERSION")"
[ "$current" = "$version" ] || fail "c/VERSION is at $current, not $version"

echo "Releasing $id $version"
if [ -n "${GITHUB_OUTPUT:-}" ]; then
  echo "version=$version" >> "$GITHUB_OUTPUT"
fi
