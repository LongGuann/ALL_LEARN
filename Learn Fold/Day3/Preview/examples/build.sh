#!/usr/bin/env bash
# ============================================================
# 一键编译并运行 examples/ 下的全部示例
#
# 用法： bash examples/build.sh           编译到当前目录然后逐个运行
#        bash examples/build.sh -q        只编译，不运行
# ============================================================
set -u

cd "$(dirname "$0")" || exit 1

QUIET=0
[ "${1:-}" = "-q" ] && QUIET=1

ERRLOG=$(mktemp) || exit 1
trap 'rm -f "$ERRLOG"' EXIT INT TERM

FAIL=0
for src in 01_callback 02_inline 03_static 04_recursion 05_struct; do
    if gcc -O2 -Wall -Wextra -o "$src" "$src.c" 2>"$ERRLOG"; then
        if [ -s "$ERRLOG" ]; then
            echo "构建 $src  OK（但有警告，建议看一眼）："
            sed 's/^/    /' "$ERRLOG"
        else
            echo "构建 $src  OK（无警告）"
        fi
        if [ "$QUIET" -eq 0 ]; then
            echo "-------- 运行 $src --------"
            "./$src"
            echo
        fi
    else
        echo "构建 $src  失败："
        sed 's/^/    /' "$ERRLOG"
        FAIL=1
    fi
done

if [ "$FAIL" -eq 0 ]; then
    echo "全部示例构建成功。"
    [ "$QUIET" -eq 0 ] && echo "（想单独玩某个示例：./01_callback 等；04 还可以试 ./04_recursion blow）"
else
    echo "有示例构建失败，见上面的报错。" >&2
fi
exit "$FAIL"
