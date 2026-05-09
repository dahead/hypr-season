#!/usr/bin/env bash
# Build hypr-season against the locally installed Hyprland.
# Outputs build/libhypr-season.so. Does not deploy.
set -euo pipefail

cd "$(dirname "$0")/.."

if ! command -v meson >/dev/null 2>&1; then
  echo "error: meson not found. install meson + ninja." >&2
  exit 1
fi

if ! command -v ninja >/dev/null 2>&1; then
  echo "error: ninja not found. install ninja-build." >&2
  exit 1
fi

if ! pkg-config --exists hyprland; then
  echo "error: hyprland.pc not found in pkg-config path." >&2
  echo "       on Arch, install the 'hyprland' package (it ships headers)." >&2
  exit 1
fi

HYPR_VERSION="$(pkg-config --modversion hyprland)"
echo "building hypr-season against hyprland ${HYPR_VERSION}"

if [[ ! -d build ]]; then
  meson setup build --buildtype=release
fi

meson compile -C build

OUT="build/libhypr-season.so"
if [[ ! -f "${OUT}" ]]; then
  echo "error: build did not produce ${OUT}" >&2
  exit 1
fi

ls -la "${OUT}"
echo "done."
