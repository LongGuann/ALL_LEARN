#!/usr/bin/env bash
set -euo pipefail
ROOT=$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")/.." && pwd)
TARGET=${1:-desktop}
UI=${2:-starter}
if [[ "$UI" != starter && "$UI" != squareline ]]; then
    echo "Usage: $0 [desktop|headless|rk3568] [starter|squareline]" >&2
    exit 2
fi
ARGS=(-S "$ROOT" -B "$ROOT/build/$TARGET-$UI" -G Ninja -DCMAKE_BUILD_TYPE=Release)
case "$TARGET" in
    desktop) ARGS+=(-DAPP_BACKEND=X11 -DAPP_STATIC=OFF) ;;
    headless) ARGS+=(-DAPP_BACKEND=HEADLESS -DAPP_STATIC=OFF) ;;
    rk3568) ARGS+=(-DAPP_BACKEND=FBDEV -DAPP_STATIC=ON
        "-DCMAKE_TOOLCHAIN_FILE=$ROOT/cmake/toolchains/aarch64-linux-gnu.cmake") ;;
    *) echo "Unknown target: $TARGET (desktop, headless, rk3568)" >&2; exit 2 ;;
esac
if [[ "$UI" == squareline ]]; then ARGS+=(-DAPP_USE_SQUARELINE=ON)
else ARGS+=(-DAPP_USE_SQUARELINE=OFF); fi
JOBS=${BUILD_JOBS:-$(getconf _NPROCESSORS_ONLN)}
if (( JOBS > 8 )); then JOBS=8; fi
cmake "${ARGS[@]}"
cmake --build "$ROOT/build/$TARGET-$UI" --parallel "$JOBS"
mkdir -p -- "$ROOT/bin/$TARGET-$UI"
cp -- "$ROOT/build/$TARGET-$UI/lvgl_demo" "$ROOT/bin/$TARGET-$UI/lvgl_demo"
echo "Built: $ROOT/bin/$TARGET-$UI/lvgl_demo"
