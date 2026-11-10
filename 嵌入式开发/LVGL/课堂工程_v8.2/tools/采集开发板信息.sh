#!/bin/sh
# Read-only collection. Run on the RK3568 board, not on the Ubuntu PC.
printf '\n[Architecture]\n'
uname -m
getconf LONG_BIT 2>/dev/null || true
printf '\n[Model]\n'
if [ -r /proc/device-tree/model ]; then
    tr '\000' '\n' < /proc/device-tree/model
fi
printf '\n[OS]\n'
if [ -r /etc/os-release ]; then cat /etc/os-release; fi
printf '\n[C library]\n'
ldd --version 2>&1 | head -n 1
printf '\n[Framebuffer / DRM]\n'
ls -l /dev/fb* /dev/dri/card* 2>/dev/null || true
for entry in /sys/class/graphics/fb*; do
    [ -d "$entry" ] || continue
    printf '\n%s\n' "$entry"
    for field in name virtual_size bits_per_pixel; do
        if [ -r "$entry/$field" ]; then
            printf '%s: ' "$field"
            cat "$entry/$field"
        fi
    done
done
printf '\n[Input devices]\n'
if [ -r /proc/bus/input/devices ]; then cat /proc/bus/input/devices; fi
printf '\n[Input links]\n'
ls -l /dev/input/by-path /dev/input/by-id 2>/dev/null || true
printf '\n[Display session]\n'
printf 'XDG_SESSION_TYPE=%s\nDISPLAY=%s\nWAYLAND_DISPLAY=%s\n' \
    "${XDG_SESSION_TYPE-}" "${DISPLAY-}" "${WAYLAND_DISPLAY-}"
