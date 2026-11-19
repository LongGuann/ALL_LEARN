#!/usr/bin/env bash
set -euo pipefail
ROOT=$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")/.." && pwd)
TARGET=desktop
UI=starter
if [[ "${1:-}" == desktop || "${1:-}" == headless || "${1:-}" == rk3568 ]]; then TARGET=$1; shift; fi
if [[ "${1:-}" == starter || "${1:-}" == squareline ]]; then UI=$1; shift; fi
if [[ "$TARGET" == rk3568 && $(uname -m) != aarch64 ]]; then
    echo "This target runs on an aarch64 board. Copy bin/rk3568-$UI/lvgl_demo to the board first." >&2
    exit 2
fi
if [[ "$TARGET" != rk3568 || ! -x "$ROOT/bin/$TARGET-$UI/lvgl_demo" ]]; then
    "$ROOT/scripts/build.sh" "$TARGET" "$UI"
fi
exec "$ROOT/bin/$TARGET-$UI/lvgl_demo" "$@"
