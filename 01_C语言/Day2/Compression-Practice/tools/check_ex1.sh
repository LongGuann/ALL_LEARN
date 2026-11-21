#!/usr/bin/env bash
# ============================================================
# 练习1 自测脚本：健壮性修复
# 用法（在本文件夹下运行）:
#   bash tools/check_ex1.sh ex1.c
# ============================================================
set -u

SRC="${1:-ex1.c}"
TMP="$(mktemp -d)"
trap 'rm -rf "$TMP"' EXIT

pass=0
fail=0
ok()   { echo "  [通过] $1"; pass=$((pass+1)); }
bad()  { echo "  [未通过] $1"; fail=$((fail+1)); }

echo "== 练习1 自测：$SRC =="

# ---------- 检查 1：编译零警告（-Wall -Wextra） ----------
if [ ! -f "$SRC" ]; then
    echo "找不到源文件 $SRC（在本文件夹下创建它，见练习1题目）"
    exit 1
fi
# 注意：必须带 -O2。Ubuntu 的 gcc 只有在开优化时才启用 _FORTIFY_SOURCE，
# 而 fgets 的 "-Wunused-result"（返回值没检查）警告只有在 fortify 生效时才出现。
echo "[1/4] 编译检查（-O2 -Wall -Wextra，要求零输出）"
warn="$(gcc -std=c11 -O2 -Wall -Wextra -o "$TMP/ex1" "$SRC" 2>&1)"
if [ ! -x "$TMP/ex1" ]; then
    echo "$warn"
    echo "  编译没能生成可执行文件，先修语法错误"
    exit 1
fi
if [ -z "$warn" ]; then
    ok "零警告通过"
else
    echo "$warn" | sed 's/^/    | /'
    bad "还有编译警告/信息（参考评审笔记 问题5：-Wsign-compare 和 -Wunused-result）"
fi

# ---------- 检查 2：正常输入行为与 Test1 一致 ----------
echo "[2/4] 正常输入行为"
check_case() {  # $1=输入(不含换行) $2=期望输出(不含换行) $3=说明
    local got
    got="$(printf '%s\n' "$1" | "$TMP/ex1")"
    if [ "$got" = "$2" ]; then
        ok "$3：'$1' -> '$got'"
    else
        bad "$3：'$1' 期望 '$2'，实际 '$got'"
    fi
}
check_case "aabbbccc" "2a3b3c" "基本压缩"
check_case "a" "a" "单字符"
check_case "abcdef" "abcdef" "无重复"
check_case "aaaaaaaaaaaaaaaaaaa" "19a" "19个相同字符"
check_case "" "" "空行"

# ---------- 检查 3：EOF 健壮性（评审笔记 问题1） ----------
echo "[3/4] EOF 输入（printf '' | 程序）"
out="$(printf '' | MALLOC_PERTURB_=42 "$TMP/ex1")"
rc=$?
if [ "$out" = "" ]; then
    ok "没有输出垃圾内容"
else
    echo "    实际 stdout: $(printf '%s' "$out" | xxd | head -2 | sed 's/^/    | /')"
    bad "输出了垃圾内容——fgets 返回 NULL 时你没有提前退出，程序在扫描未初始化的内存"
fi
if [ "$rc" -ne 0 ]; then
    ok "退出码非 0（rc=$rc）"
else
    bad "退出码是 0——EOF 应该在检查 fgets 返回值后以非 0 退出"
fi

# ---------- 检查 4：AddressSanitizer ----------
echo "[4/4] AddressSanitizer 内存检查（EOF 输入 + 普通输入）"
if gcc -std=c11 -fsanitize=address -g -o "$TMP/ex1_asan" "$SRC" 2>/dev/null; then
    asan_out="$(printf '' | "$TMP/ex1_asan" 2>&1 || true)"
    asan_out2="$(printf 'aabbbccc\n' | "$TMP/ex1_asan" 2>&1 || true)"
    if printf '%s\n%s' "$asan_out" "$asan_out2" | grep -q "Sanitizer"; then
        printf '%s\n' "$asan_out" "$asan_out2" | grep -A2 "Sanitizer" | head -8 | sed 's/^/    | /'
        bad "ASan 报告了内存问题（上面是摘要）"
    else
        ok "ASan 无报告（无越界、无泄漏）"
    fi
else
    bad "ASan 编译失败（正常 gcc 能过的话，这里一般也能过；把报错发我看看）"
fi

echo "== 结果：通过 $pass 项，未通过 $fail 项 =="
[ "$fail" -eq 0 ] && echo "练习1 完成！可以进入练习2。" || echo "还有未通过项，对照上面的提示修改。"
exit "$([ "$fail" -eq 0 ] && echo 0 || echo 1)"
