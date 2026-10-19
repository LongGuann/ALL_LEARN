#!/usr/bin/env bash
# ============================================================
# 数据结构测试台总入口
#
# 对 tests/test_01..07 每个文件：
#   1. 用 -O2 -Wall -Wextra -Wpedantic 编译并运行；
#   2. 用 -O1 -g -fsanitize=address,undefined 再编译运行一遍；
#   3. 汇总 __RESULT__，任何失败/ASan 报告都会让脚本返回非 0。
#
# 用法：
#   bash tests/run_tests.sh             全部
#   bash tests/run_tests.sh 01 03       只跑指定编号
#   bash tests/run_tests.sh -q          少打印（只显示每个测试的结果行）
# ============================================================
set -u

cd "$(dirname "$0")/.." || exit 1

CC="${CC:-gcc}"
NORMAL_FLAGS="-std=c11 -O2 -Wall -Wextra -Wpedantic"
ASAN_FLAGS="-std=c11 -O1 -g -fsanitize=address,undefined -Wall -Wextra -Wpedantic"

QUIET=0
WANT=()
for arg in "$@"; do
    case "$arg" in
        -q) QUIET=1 ;;
        *)  WANT+=("$arg") ;;
    esac
done

TMP=$(mktemp -d) || exit 1
trap 'rm -rf "$TMP"' EXIT INT TERM

selected() {
    [ ${#WANT[@]} -eq 0 ] && return 0
    local name="$1"
    for w in "${WANT[@]}"; do
        case "$name" in
            *"$w"*) return 0 ;;
        esac
    done
    return 1
}

# 超时保护：错误实现可能死循环；这里也防自己的测试写错。
run_with_timeout() {
    local secs="$1"; shift
    if command -v timeout >/dev/null 2>&1; then
        timeout "$secs" "$@"
    else
        "$@"
    fi
}

TOTAL=0
FAILED=0
SKIPPED=0

for src in tests/test_*.c; do
    name=$(basename "$src" .c)
    if ! selected "$name"; then
        SKIPPED=$((SKIPPED + 1))
        continue
    fi
    TOTAL=$((TOTAL + 1))

    echo "============================================================"
    echo "$name"
    echo "============================================================"

    # ---------- 普通构建 ----------
    if ! $CC $NORMAL_FLAGS -o "$TMP/$name" "$src" 2>"$TMP/$name.build"; then
        FAILED=$((FAILED + 1))
        echo "[构建失败]"
        sed 's/^/    /' "$TMP/$name.build"
        continue
    fi
    if [ -s "$TMP/$name.build" ]; then
        echo "[编译警告]"
        grep 'warning:' "$TMP/$name.build" | sed 's/^/    /'
    fi

    if ! run_with_timeout 60 "$TMP/$name" >"$TMP/$name.out" 2>"$TMP/$name.err"; then
        FAILED=$((FAILED + 1))
        echo "[普通运行失败]"
        [ -s "$TMP/$name.out" ] && sed 's/^/    /' "$TMP/$name.out"
        [ -s "$TMP/$name.err" ] && sed 's/^/    /' "$TMP/$name.err"
        continue
    fi

    result=$(grep '__RESULT__' "$TMP/$name.out" | tail -1)
    if [ "$QUIET" -eq 0 ]; then
        grep -v '__RESULT__' "$TMP/$name.out" | sed 's/^/    /'
    fi
    echo "    ${result:-[没有拿到 __RESULT__]}"

    # ---------- ASan 构建 ----------
    if ! $CC $ASAN_FLAGS -o "$TMP/${name}_asan" "$src" 2>"$TMP/${name}.asanbuild"; then
        FAILED=$((FAILED + 1))
        echo "[ASan 构建失败]"
        sed 's/^/    /' "$TMP/${name}.asanbuild"
        continue
    fi

    ASAN_OPTIONS=detect_leaks=1:abort_on_error=0 \
        run_with_timeout 120 "$TMP/${name}_asan" \
        >"$TMP/${name}.asanout" 2>"$TMP/${name}.asanerr"
    rc=$?

    if [ "$rc" -ne 0 ]; then
        FAILED=$((FAILED + 1))
        echo "[ASan 运行失败，退出码 $rc]"
        [ -s "$TMP/${name}.asanout" ] && tail -30 "$TMP/${name}.asanout" | sed 's/^/    /'
        [ -s "$TMP/${name}.asanerr" ] && sed 's/^/    /' "$TMP/${name}.asanerr"
        continue
    fi

    if grep -q -E 'ERROR: (AddressSanitizer|LeakSanitizer)|runtime error:' \
        "$TMP/${name}.asanerr"; then
        FAILED=$((FAILED + 1))
        echo "[ASan 报告了问题]"
        sed 's/^/    /' "$TMP/${name}.asanerr"
        continue
    fi

    asan_result=$(grep '__RESULT__' "$TMP/${name}.asanout" | tail -1)
    echo "    ASan: ${asan_result:-[没有拿到 __RESULT__]}"
    echo
done

echo "============================================================"
echo "汇总：运行 $TOTAL 个测试，失败 $FAILED 个，跳过 $SKIPPED 个"
echo "============================================================"

if [ "$FAILED" -ne 0 ]; then
    exit 1
fi
