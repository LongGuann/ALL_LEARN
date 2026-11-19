#!/bin/sh
set -eu
cd -- "$(dirname -- "$0")"
case "$(uname -m)" in
    aarch64|arm64) ;;
    *) echo '这个脚本用于 RK3568 ARM64 开发板；Ubuntu 电脑请运行 ./启动墨序桌面预览.sh'; exit 1 ;;
esac
if [ "$#" -gt 0 ]; then INK_BACKEND_URL="$1"; export INK_BACKEND_URL; fi
if [ -n "${INK_BACKEND_URL:-}" ]; then
    echo "墨序联网预览：$INK_BACKEND_URL"
else
    echo '未设置后台地址，进入本地多版式演示。联网用法：./启动墨序_RK3568.sh http://电脑IP:8765'
fi
exec ./demo
