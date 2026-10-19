#!/usr/bin/env bash
# ============================================================
# 一键编译并运行 examples/ 下的全部示例
#
# 用法：
#   bash examples/build.sh         编译 + 运行全部
#   bash examples/build.sh -q      只编译，不运行
#
# 所有二进制文件都建在临时目录里，不会污染仓库。
# ============================================================
set -u

cd "$(dirname "$0")" || exit 1

CC="${CC:-gcc}"
CFLAGS="-std=c11 -O2 -Wall -Wextra -Wpedantic"
QUIET=0
[ "${1:-}" = "-q" ] && QUIET=1

TMP=$(mktemp -d) || exit 1
trap 'rm -rf "$TMP"' EXIT INT TERM

FAIL=0
for src in \
    00_memory_model \
    01_vector \
    02_list \
    03_stack_queue \
    04_bst \
    05_heap \
    06_hashmap \
    07_graph
do
    if ! $CC $CFLAGS -o "$TMP/$src" "$src.c" 2>"$TMP/$src.err"; then
        echo "构建 $src  失败："
        sed 's/^/    /' "$TMP/$src.err"
        FAIL=1
        continue
    fi

    if [ -s "$TMP/$src.err" ]; then
        echo "构建 $src  OK（有警告）："
        sed 's/^/    /' "$TMP/$src.err"
    else
        echo "构建 $src  OK（无警告）"
    fi

    if [ "$QUIET" -eq 0 ]; then
        echo "-------- 运行 $src --------"
        "$TMP/$src"
        echo
    fi
done

if [ "$FAIL" -eq 0 ]; then
    echo "全部示例构建成功。"
else
    echo "有示例构建失败，见上面。" >&2
fi
exit "$FAIL"
