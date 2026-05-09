#!/usr/bin/env bash
# Install / deploy hypr-season Hyprland plugin.
#
# Behaviour:
#   1. Build into build/libhypr-season.so via scripts/build-linux.sh.
#   2. Detect whether the SAME .so path we are about to overwrite is
#      currently mapped into a running Hyprland process. If yes: refuse
#      to copy — overwriting a live-mapped plugin .so makes Hyprland
#      crash on the next unload (the ELF gets unmapped from underneath
#      the dlopen handle).
#   3. If not loaded: copy build/libhypr-season.so -> <target>/libhypr-season.so.
#   4. Print the exact `hyprctl plugin load` command (the user runs it).
#
# Default target: repo root (so the path stays stable for the
# `plugin = ...` line in hyprland.conf). Override with --target=<dir>.
#
# Usage:
#   scripts/install.sh                 # build + deploy to repo root
#   scripts/install.sh --target=/opt/hypr-plugins   # alternate location
#   scripts/install.sh --no-build      # skip rebuild, just deploy
#   scripts/install.sh --force         # bypass the "is-loaded?" guard
set -euo pipefail

SCRIPT_DIR="$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")" &>/dev/null && pwd)"
PROJECT_DIR="$(dirname -- "$SCRIPT_DIR")"
BUILD_DIR="$PROJECT_DIR/build"

TARGET_DIR="$PROJECT_DIR"
DO_BUILD=1
FORCE=0

for arg in "$@"; do
  case "$arg" in
    --target=*)   TARGET_DIR="${arg#--target=}" ;;
    --no-build)   DO_BUILD=0 ;;
    --force)      FORCE=1 ;;
    -h|--help)
      sed -n '2,/^set -euo/p' "$0" | sed 's/^# \{0,1\}//'
      exit 0
      ;;
    *)
      echo "ERROR: unknown argument: $arg" >&2
      exit 2
      ;;
  esac
done

TARGET="$TARGET_DIR/libhypr-season.so"
SRC="$BUILD_DIR/libhypr-season.so"

# ---- 1. build ----
if [[ "$DO_BUILD" == 1 ]]; then
  "$SCRIPT_DIR/build-linux.sh"
fi

if [[ ! -f "$SRC" ]]; then
  echo "ERROR: $SRC not found. Run without --no-build first." >&2
  exit 1
fi

# ---- 2. is-target-loaded guard ----
loaded_pids=()
if [[ -e "$TARGET" ]]; then
  # Resolve to the realpath both sides; /proc/*/maps records the path
  # that was passed to dlopen. We compare both literal and realpath.
  target_real="$(readlink -f "$TARGET" 2>/dev/null || echo "$TARGET")"
  for maps in /proc/[0-9]*/maps; do
    [[ -r "$maps" ]] || continue
    if grep -qE "[[:space:]]($TARGET|$target_real)$" "$maps" 2>/dev/null; then
      pid="${maps#/proc/}"; pid="${pid%/maps}"
      loaded_pids+=("$pid")
    fi
  done
fi

if (( ${#loaded_pids[@]} > 0 )); then
  echo "Plugin currently mapped into PID(s): ${loaded_pids[*]}"
  for pid in "${loaded_pids[@]}"; do
    if [[ -r "/proc/$pid/comm" ]]; then
      echo "  PID $pid -> $(cat /proc/$pid/comm)"
    fi
  done
  if [[ "$FORCE" == 0 ]]; then
    cat <<EOF >&2

REFUSING to overwrite a mapped .so — would crash Hyprland on next unload.

Recommended:
  hyprctl plugin unload $TARGET     # use the FULL PATH, not the name
  scripts/install.sh                # then re-run

Or override with --force (you accept the risk).
EOF
    exit 1
  fi
  echo "WARNING: --force given, overwriting anyway."
fi

# ---- 3. copy ----
mkdir -p "$TARGET_DIR"
install -m 0755 "$SRC" "$TARGET"
echo "OK -> $TARGET"

# ---- 4. next steps ----
cat <<EOF

Next steps:
  hyprctl plugin load $TARGET

If you put 'plugin = $TARGET' into hyprland.conf, a 'hyprctl reload'
also picks it up. To swap versions later:
  hyprctl plugin unload $TARGET
  scripts/install.sh
  hyprctl plugin load   $TARGET
EOF
