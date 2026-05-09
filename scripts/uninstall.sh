#!/usr/bin/env bash
# Remove the deployed plugin. Refuses if currently dlopen'd.
set -euo pipefail

TARGET_DIR="${HOME}/.local/share/hyprland/plugins"

while [[ $# -gt 0 ]]; do
  case "$1" in
    --target=*) TARGET_DIR="${1#*=}" ;;
    --target)   shift; TARGET_DIR="$1" ;;
    -h|--help)  echo "usage: $0 [--target=DIR]"; exit 0 ;;
    *) echo "unknown arg: $1" >&2; exit 1 ;;
  esac
  shift
done

TARGET="${TARGET_DIR}/libhypr-season.so"

if [[ ! -e "${TARGET}" ]]; then
  echo "nothing to remove: ${TARGET}"
  exit 0
fi

REAL="$(realpath "${TARGET}" 2>/dev/null || true)"
LIVE=0
for m in /proc/[0-9]*/maps; do
  [[ -r "${m}" ]] || continue
  if grep -qsF "${TARGET}" "${m}" 2>/dev/null \
     || { [[ -n "${REAL}" ]] && grep -qsF "${REAL}" "${m}" 2>/dev/null; }; then
    LIVE=1
    break
  fi
done

if [[ "${LIVE}" -eq 1 ]]; then
  echo "error: ${TARGET} is currently mapped." >&2
  echo "       run: hyprctl plugin unload ${TARGET}" >&2
  exit 2
fi

rm -f "${TARGET}"
echo "removed: ${TARGET}"
