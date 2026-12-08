#!/usr/bin/env bash
set -euo pipefail

PACKAGES=(
  "Corely.DeviceLink:Corely.DeviceLink:Corely.DeviceLink/Corely.DeviceLink.csproj"
  "Corely.DeviceLink.MicroPython:micropython/devicelink:micropython/package.json"
  "Corely.DeviceLink.Dart:dart/lib:dart/pubspec.yaml"
)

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
  local text
  if [ -z "$1" ]; then text="$(cat "$2")"; else text="$(git show "$(at_tag "$1" "$2")" 2>/dev/null || true)"; fi
  case "$2" in
    *.csproj) echo "$text" | sed -n 's:.*<Version>\(.*\)</Version>.*:\1:p' | head -1 ;;
    *.json) echo "$text" | python -c 'import json, sys; print(json.load(sys.stdin)["version"])' ;;
    *.yaml) echo "$text" | sed -n 's/^version: *\(.*\)$/\1/p' | head -1 ;;
  esac
}

stale=()

for entry in "${PACKAGES[@]}"; do
  IFS=: read -r id source versioned <<< "$entry"
  tag="$(git describe --tags --abbrev=0 --match "$id-v*" 2>/dev/null || true)"
  if [ -z "$tag" ]; then
    echo "  $id: no $id-v* tag yet, skipped"
    continue
  fi
  if ! changed_since "$tag" "$source" "$versioned"; then
    echo "  $id: unchanged since $tag"
    continue
  fi
  current="$(read_version "" "$versioned")"
  tagged="$(read_version "$tag" "$versioned")"
  if [ "$current" = "$tagged" ]; then
    echo "  $id: CHANGED since $tag but still $current"
    stale+=("$id ($current)")
  else
    echo "  $id: changed since $tag, $tagged -> $current"
  fi
done

if [ ${#stale[@]} -eq 0 ]; then
  echo "All changed packages have a new version."
  exit 0
fi

echo
echo "Changed without a version bump:"
printf '  %s\n' "${stale[@]}"
echo
echo "Bump the version before tagging if these are meant to ship."
