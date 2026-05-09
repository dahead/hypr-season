#!/usr/bin/env bash
# Safe-deploy build/libhypr-season.so to the Hyprland plugin directory.
# Refuses to overwrite a .so that is currently mapped into a running
# Hyprland process (would cause SIGBUS). Override with --force.
set -euo pipefail

cd "$(dirname "$0")/.."

TARGET_DIR="${HOME}/.local/share/hyprland/plugins"
FORCE=0

while [[ $# -gt 0 ]]; do
  case "$1" in
    --target=*) TARGET_DIR="${1#*=}" ;;
    --target)   shift; TARGET_DIR="$1" ;;
    --force)    FORCE=1 ;;
    -h|--help)
      cat <<EOF
usage: $0 [--target=DIR] [--force]
  --target=DIR  install dir (default: ${TARGET_DIR})
  --force       overwrite even when the target is currently dlopen'd
EOF
      exit 0
      ;;
    *) echo "unknown arg: $1" >&2; exit 1 ;;
  esac
  shift
done

SRC="$(realpath build/libhypr-season.so 2>/dev/null || true)"
if [[ -z "${SRC}" || ! -f "${SRC}" ]]; then
  echo "error: build/libhypr-season.so not found - run scripts/build-linux.sh first." >&2
  exit 1
fi

TARGET="${TARGET_DIR}/libhypr-season.so"
mkdir -p "${TARGET_DIR}"

# detect live mapping by scanning /proc/*/maps for the target path.
LIVE=0
LIVE_PIDS=""
if [[ -e "${TARGET}" ]]; then
  REAL="$(realpath "${TARGET}" 2>/dev/null || true)"
  for m in /proc/[0-9]*/maps; do
    [[ -r "${m}" ]] || continue
    if grep -qsF "${TARGET}" "${m}" 2>/dev/null \
       || { [[ -n "${REAL}" ]] && grep -qsF "${REAL}" "${m}" 2>/dev/null; }; then
      LIVE=1
      LIVE_PIDS="${LIVE_PIDS} $(basename "$(dirname "${m}")")"
    fi
  done
fi

if [[ "${LIVE}" -eq 1 && "${FORCE}" -ne 1 ]]; then
  echo "error: ${TARGET} is currently mapped into PID(s):${LIVE_PIDS}" >&2
  echo "       run: hyprctl plugin unload ${TARGET}" >&2
  echo "       or pass --force (will unlink-then-write; running session keeps old code until session restart)" >&2
  exit 2
fi

# unlink-then-write: kernel keeps the deleted-but-mapped inode alive for
# the running compositor; the new file gets a fresh inode at the same path.
rm -f "${TARGET}"
install -m 0755 "${SRC}" "${TARGET}"

echo "installed: ${TARGET}"
echo "add to hyprland.conf:"
echo "  plugin = ${TARGET}"
