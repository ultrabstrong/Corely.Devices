#!/usr/bin/env bash
set -euo pipefail

PACKAGE_ID="Corely.MicroPython"

prefix="$(git rev-parse --show-prefix)"

at_tag() {
  if git cat-file -e "$1:$prefix$2" 2>/dev/null; then
    echo "$1:$prefix$2"
  else
    echo "$1:$2"
  fi
}

changed_since() {
  local path
  for path in "${@:2}"; do
    git cat-file -e "$(at_tag "$1" "$path")" 2>/dev/null || return 0
    git diff --quiet "$(at_tag "$1" "$path")" "HEAD:$prefix$path" -- || return 0
  done
  return 1
}

read_version() {
  if [ -z "$1" ]; then
    python -c 'import json; print(json.load(open("package.json"))["version"])'
  else
    git show "$(at_tag "$1" package.json)" 2>/dev/null | python -c 'import json, sys; print(json.load(sys.stdin)["version"])'
  fi
}

tag="$(git describe --tags --abbrev=0 --match "$PACKAGE_ID-v*" 2>/dev/null || true)"
if [ -z "$tag" ]; then
  echo "  $PACKAGE_ID: no $PACKAGE_ID-v* tag yet, skipped"
  exit 0
fi

if ! changed_since "$tag" corely package.json sensors.json; then
  echo "  $PACKAGE_ID: unchanged since $tag"
  exit 0
fi

current="$(read_version "")"
tagged="$(read_version "$tag")"

if [ "$current" = "$tagged" ]; then
  echo "  $PACKAGE_ID: CHANGED since $tag but still $current"
  echo
  echo "Bump \"version\" in package.json before tagging if this is meant to ship."
else
  echo "  $PACKAGE_ID: changed since $tag, $tagged -> $current"
fi
