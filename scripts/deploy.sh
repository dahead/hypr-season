#!/usr/bin/env bash
# Convenience wrapper: build then install.
# All flags are passed through to install.sh (--target=DIR, --force).
set -euo pipefail

HERE="$(dirname "$0")"
"${HERE}/build-linux.sh"
"${HERE}/install.sh" "$@"
