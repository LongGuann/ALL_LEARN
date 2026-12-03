#!/usr/bin/env bash
# RK3568 开发板一键部署脚本
# 用法: ./scripts/deploy_rk3568.sh <板卡IP> [用户名，默认 root] [远程目录，默认 /root/rk3568_smart_im]

set -euo pipefail

BOARD_IP="${1:-}"
BOARD_USER="${2:-root}"
REMOTE_DIR="${3:-/root/rk3568_smart_im}"

if [[ -z "$BOARD_IP" ]]; then
    echo "用法: $0 <RK3568_IP> [user=root] [remote_dir=/root/rk3568_smart_im]"
    echo "示例: $0 192.168.1.100 root"
    exit 1
fi

BIN_PATH="build_rk3568/im_client"
if [[ ! -f "$BIN_PATH" ]]; then
    echo "[错误] 未找到交叉编译产物 $BIN_PATH，请先执行："
    echo "  cmake -B build_rk3568 -DCMAKE_TOOLCHAIN_FILE=cmake/rk3568_toolchain.cmake -DBUILD_TARGET=RK3568 -DRK3568_SYSROOT=/path/to/sysroot"
    echo "  cmake --build build_rk3568 --target im_client -j"
    exit 1
fi

echo "==> 1. 校验可执行文件架构:"
file "$BIN_PATH"

echo "==> 2. 在开发板创建目标目录: ${BOARD_USER}@${BOARD_IP}:${REMOTE_DIR}"
ssh "${BOARD_USER}@${BOARD_IP}" "mkdir -p ${REMOTE_DIR}/assets/fonts ${REMOTE_DIR}/client ${REMOTE_DIR}/logs"

echo "==> 3. 推送可执行程序、汉仪文黑字库与配置文件..."
scp "$BIN_PATH" "${BOARD_USER}@${BOARD_IP}:${REMOTE_DIR}/im_client"
scp "assets/fonts/zh_sans.ttf" "${BOARD_USER}@${BOARD_IP}:${REMOTE_DIR}/assets/fonts/zh_sans.ttf"

if [[ -f "client/config.json" ]]; then
    scp "client/config.json" "${BOARD_USER}@${BOARD_IP}:${REMOTE_DIR}/client/config.json"
else
    scp "client/config.example.json" "${BOARD_USER}@${BOARD_IP}:${REMOTE_DIR}/client/config.json"
    echo "[提示] 已复制示例配置，请上板后编辑 ${REMOTE_DIR}/client/config.json 填入服务端 IP 与 API Key"
fi

echo "==> 4. 部署完成！SSH 登录开发板运行："
echo "  cd ${REMOTE_DIR}"
echo "  chmod +x ./im_client"
echo "  # 如需指定触摸节点或根证书，可设置环境变量："
echo "  # export LVGL_FBDEV=/dev/fb0"
echo "  # export LVGL_EVDEV=/dev/input/event6"
echo "  # export IM_CA_BUNDLE=/etc/ssl/certs/ca-certificates.crt"
echo "  ./im_client"
