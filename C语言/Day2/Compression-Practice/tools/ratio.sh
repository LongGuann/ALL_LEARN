#!/usr/bin/env bash
# ============================================================
# 练习4 用：统计某个样本文件的压缩率 + 顺带做一次往返校验
# 用法（在本文件夹下运行）:
#   bash tools/ratio.sh ./ex3 samples/repeats.txt
# ============================================================
set -u

PROG="${1:?用法: bash tools/ratio.sh <程序> <样本文件>   例: bash tools/ratio.sh ./ex3 samples/repeats.txt}"
FILE="${2:?用法: bash tools/ratio.sh <程序> <样本文件>}"

TMP="$(mktemp -d)"
trap 'rm -rf "$TMP"' EXIT

if ! "$PROG" e < "$FILE" > "$TMP/enc" 2>"$TMP/err1"; then
    echo "编码失败（退出码 $?）：$(head -1 "$TMP/err1")"
    exit 1
fi
if ! "$PROG" d < "$TMP/enc" > "$TMP/dec" 2>"$TMP/err2"; then
    echo "解码失败（退出码 $?）：$(head -1 "$TMP/err2")"
    exit 1
fi

orig=$(wc -c < "$FILE")
enc=$(wc -c < "$TMP/enc")

if cmp -s "$FILE" "$TMP/dec"; then
    verdict="往返一致 ✓"
    rc=0
else
    verdict="往返不一致 ✗（解码结果和原文不同，先修正确性再谈压缩率）"
    rc=1
fi

printf '%-24s 原始 %6d 字节 -> 编码 %6d 字节\n' "$(basename "$FILE")" "$orig" "$enc"
awk -v o="$orig" -v e="$enc" 'BEGIN { printf "%-24s 压缩率 %6.1f%%（越小越好）\n", "", e*100/o }'
echo "$verdict"
exit "$rc"
