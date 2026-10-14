#!/usr/bin/env bash
# ============================================================
# inline 实证脚本：不靠"据说"，让汇编和链接器自己说话
#
# 用法： bash tools/inline_check.sh        （在 Preview/ 目录下跑）
#
# 做两件事：
#   一、编译 examples/02_inline.c 到汇编，看 max_inline / max_plain
#       这两个函数在 -O0 和 -O2 下到底有没有被内联；
#   二、现场复现"头文件里写 inline 导致链接失败"这个经典坑，
#       并对比 static inline 为什么没事。
# ============================================================
set -u

cd "$(dirname "$0")/.." || exit 1     # 切到 Preview/

if ! command -v gcc >/dev/null 2>&1; then
    echo "找不到 gcc，先装编译器。" >&2
    exit 1
fi

SRC=examples/02_inline.c
if [ ! -f "$SRC" ]; then
    echo "找不到 $SRC，请确认你在 Preview/ 目录下运行本脚本。" >&2
    exit 1
fi

echo "=============================================================="
echo " 第一件事：函数到底有没有被内联（看汇编里有不有这个符号）"
echo "=============================================================="
echo
echo "原理：如果编译器把函数体摊开贴到调用点上，就不再需要一个独立的"
echo "      函数实体，汇编里也就找不到以它名字命名的标签。"
echo "      —— 找不到标签，说明内联了；找得到，说明至少被调用了一次真实调用。"
echo

check_one() {
    local opt="$1"
    local asm
    asm=$(gcc "$opt" -S -o - "$SRC" 2>/dev/null)
    if [ -z "$asm" ]; then
        echo "  $opt : 编译失败，跳过"
        return
    fi
    for fn in max_inline max_plain; do
        if printf '%s\n' "$asm" | grep -qE "^${fn}:"; then
            printf "  %-4s  %-11s -> 汇编里有这个标签，没被内联\n" "$opt" "$fn"
        else
            printf "  %-4s  %-11s -> 汇编里没有这个标签，已经被内联掉了\n" "$opt" "$fn"
        fi
    done
}

check_one -O0
echo
check_one -O2
echo
echo "对照一下这两组结论，你会看到：写不写 inline 影响不大，"
echo "真正决定它有没有被内联的是优化等级 —— 编译器自己会做决定。"
echo
echo "顺带看一个更狠的：-O2 下整个 main 里还剩下哪些函数调用？"
echo
echo "  \$ gcc -O2 -S examples/02_inline.c -o - | sed -n '/^main:/,/\.size.*main/p' | grep call"
gcc -O2 -S -o - "$SRC" 2>/dev/null | sed -n '/^main:/,/^\s*\.size\s*main/p' | grep 'call' | sort | uniq -c | sed 's/^/    /'
echo
echo "    ↑ 剩下的 call 只有 printf 和 puts，max_inline / max_plain 一次都没出现。"
echo "      它们不光被内联了，连结果都被算成了常量 —— 调用彻底消失。"
echo

echo "=============================================================="
echo " 第二件事：头文件里写 inline，为什么会链接失败"
echo "=============================================================="
echo
echo "场景：util.h 里定义了一个函数，a.c 和 b.c 都 #include 了它，"
echo "      然后一起编译。这是多文件项目的日常写法。"
echo

TMP=$(mktemp -d) || exit 1
trap 'rm -rf "$TMP"' EXIT

cat > "$TMP/util.h" <<'EOF'
inline int twice(int x) { return x * 2; }
EOF
cat > "$TMP/a.c" <<'EOF'
#include "util.h"
int fa(void) { return twice(3); }
EOF
cat > "$TMP/b.c" <<'EOF'
#include "util.h"
int fb(void) { return twice(4); }
EOF
cat > "$TMP/m.c" <<'EOF'
#include <stdio.h>
int fa(void); int fb(void);
int main(void) { printf("%d %d\n", fa(), fb()); return 0; }
EOF

run_link() {
    local tag="$1" opt="$2"
    local out
    out=$(cd "$TMP" && gcc -Wall -Wextra "$opt" -o prog m.c a.c b.c 2>&1)
    if [ $? -eq 0 ]; then
        printf "  %-14s %-4s  链接成功，运行结果：%s\n" "$tag" "$opt" "$(cd "$TMP" && ./prog)"
    else
        printf "  %-14s %-4s  链接失败：%s\n" "$tag" "$opt" \
            "$(printf '%s\n' "$out" | grep -m1 'undefined reference')"
    fi
}

echo "① 只写 inline（不加 static）："
run_link "inline"        -O0
run_link "inline"        -O2
echo
sed -i 's/^inline/static inline/' "$TMP/util.h"
echo "② 改成 static inline："
run_link "static inline" -O0
run_link "static inline" -O2
echo
echo "结论（记住这一条就够用了）："
echo "  · 头文件里要放函数定义，一律写 static inline，别写光秃秃的 inline；"
echo "  · 光写 inline 的话，函数不保证有独立的实体，一旦某处没能内联"
echo "    （比如编译时没开优化），链接器就找不到它，报 undefined reference；"
echo "  · static 一出场，每个 .c 文件各自拿到一份自己的副本，问题消失。"
echo
echo "至于这里为什么 -O2 又能过：因为优化器把调用全都内联掉了，"
echo "压根没留下需要链接的引用 —— 能跑，但是运气，不是设计。"
echo
