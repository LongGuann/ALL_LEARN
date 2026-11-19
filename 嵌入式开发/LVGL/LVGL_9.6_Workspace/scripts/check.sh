#!/usr/bin/env bash
set -euo pipefail
ROOT=$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")/.." && pwd)
"$ROOT/scripts/build.sh" headless
ctest --test-dir "$ROOT/build/headless-starter" --output-on-failure
mkdir -p -- "$ROOT/validation"
"$ROOT/bin/headless-starter/lvgl_demo" --self-test --duration-ms 180 \
    --screenshot "$ROOT/validation/starter.ppm"
echo "Render: $ROOT/validation/starter.ppm"
