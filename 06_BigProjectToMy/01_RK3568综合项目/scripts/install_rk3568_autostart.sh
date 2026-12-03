#!/usr/bin/env bash
set -euo pipefail

if [[ $# -lt 1 || $# -gt 3 ]]; then
    printf '用法：%s <开发板 IP> [SSH 用户，默认 root] [首次部署的配置文件]\n' "$0" >&2
    exit 2
fi

project_dir=$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")/.." && pwd)
board="${2:-root}@$1"
client="$project_dir/build_rk3568/im_client"
config=${3:-"$project_dir/client/config.json"}
if [[ $# -lt 3 && ! -f "$config" ]]; then
    config="$project_dir/client/config.example.json"
fi

if [[ ! -x "$client" ]] || ! LC_ALL=C readelf -h "$client" | grep -q 'Machine:.*AArch64'; then
    printf '缺少 AArch64 客户端，请先构建 %s\n' "$client" >&2
    exit 1
fi
if [[ ! -r "$config" ]]; then
    printf '无法读取首次部署的配置文件 %s\n' "$config" >&2
    exit 1
fi

stage=$(mktemp -d)
trap 'rm -rf -- "$stage"' EXIT
install -m 0755 "$client" "$project_dir/scripts/S99smart-im" "$stage/"
install -m 0600 "$config" "$stage/config.json"
cp -R -- "$project_dir/assets" "$stage/assets"

remote_script=$(cat <<'SH'
set -eu
[ "$(id -u)" = 0 ] || { echo '请使用具备 root 权限的 SSH 用户' >&2; exit 1; }
app=/root/rk3568_smart_im
startup=/etc/init.d/S99smart-im
umask 027
mkdir -p "$app"
stage=$(mktemp -d "$app/.install.XXXXXX")
trap 'rm -rf "$stage"' EXIT
tar -xof - -C "$stage"
[ -x "$stage/im_client" ] && [ -x "$stage/S99smart-im" ] &&
    [ -s "$stage/assets/fonts/zh_sans.ttf" ] && [ -s "$stage/config.json" ] || {
    echo '客户端安装包不完整' >&2
    exit 1
}

# Share the init script's lock to prevent starts during installation.
exec 9> /run/rk3568-smart-im.lock
flock -x 9
mkdir -p "$app/client" "$app/logs" "$app/assets"
if [ ! -e "$app/client/config.json" ]; then
    mv "$stage/config.json" "$app/client/config.json"
fi
# Update bundled assets while preserving existing user avatars and other files.
for asset_dir in "$stage/assets/"*; do
    if [ "${asset_dir##*/}" = avatars ]; then
        cp -an "$asset_dir" "$app/assets/"
    else
        cp -a "$asset_dir" "$app/assets/"
    fi
done
mv -f "$stage/im_client" "$app/im_client"
mv -f "$stage/S99smart-im" "$startup"
printf '已安装 %s，开机入口为 %s\n' "$app" "$startup"
printf '立即启用可在板端执行 %s restart\n' "$startup"
SH
)

tar -cf - -C "$stage" . | ssh -o ConnectTimeout=10 "$board" "$remote_script"
