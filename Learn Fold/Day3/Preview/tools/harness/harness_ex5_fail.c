/* ============================================================
 * 练习 5 的"扩容失败"专项测试台
 *
 * 为什么需要单独一个测试台？
 *
 * 练习 5 要求："扩容失败返回 0，并且不要破坏原来的数据。"
 * 但这件事在正常环境里**测不出来** —— 内存那么富裕，realloc 从来不失败。
 * 于是"忘了接住 realloc 的返回值"这种写法平时跑得好好的，
 * 一直到某台内存紧张的机器上才突然崩掉。
 *
 * 这个测试台用链接器的 --wrap 功能，把 realloc 偷偷换成一个
 * "我想让它失败它就失败"的版本，人为制造内存不足，看看你的代码扛不扛得住。
 *
 * 单独跑：
 *   cd Preview
 *   gcc -O2 -Wall -Wextra -DTEST_NO_MAIN -I exercises \
 *       -Wl,--wrap=realloc -o /tmp/h5f tools/harness/harness_ex5_fail.c && /tmp/h5f
 *
 * 注意 -Wl,--wrap=realloc 不能少：少了它，__wrap_realloc 不会被调用，
 * 这个测试就变成了"什么都没测"。
 * ============================================================ */
#include <stddef.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* 链接器给的两个"真货"：带了 --wrap 之后，
 * 代码里的 realloc 会被换成 __wrap_realloc，
 * 而 __wrap_realloc 里可以调 __real_realloc 拿到原本那个。*/
void *__real_realloc(void *p, size_t n);
void *__real_malloc(size_t n);

/* 为什么这里必须写 volatile？
 *
 * 因为不写会出静默的错。g_fail_realloc 是 static（本文件私有），
 * 编译器知道外面谁也看不到它；而 realloc 在编译器眼里是"它认识的标准库函数"，
 * 不会去读你这个文件私有的变量。于是它认为：
 *
 *     g_fail_realloc = 1;   ...（没人读）...   g_fail_realloc = 0;
 *
 * 这两句什么也没干，可以删掉 —— 然后把赋值优化掉了，
 * 我们就变成了"测试什么都没测，却显示通过"。
 *
 * volatile 的意思是"这个变量的每一次读写都可能被别人用掉，不许优化"。
 * 这种"给测试注入故障"的代码离了 volatile 基本都不工作。
 */
static volatile int g_fail_realloc = 0;

void *__wrap_realloc(void *p, size_t n) {
    if (g_fail_realloc) {
        return NULL;            /* 假装"内存不够了" */
    }
    return __real_realloc(p, n);
}

#include "ex5_integration.c"    /* 你的实现 */

static int g_pass = 0, g_fail = 0;

static void check(int cond, const char *what) {
    if (cond) {
        g_pass++;
    } else {
        g_fail++;
        printf("  [失败] %s\n", what);
    }
}

int main(void) {
    puts("========== 练习 5 · 扩容失败专项 ==========\n");
    puts("这一轮会故意让 realloc 失败，看你会不会把原来的数据搞坏。");
    puts("");

    /* ---- 第一步：正常地填满初始容量 ---- */
    IntVec v;
    memset(&v, 0x7F, sizeof v);
    if (vec_init(&v, 4) != 1) {
        printf("  [失败] vec_init(&v, 4) 就失败了，后面的测不了。\n");
        printf("__RESULT__ pass=0 fail=1\n");
        fflush(stdout);
        return 1;
    }

    int ok = 1;
    for (int i = 0; i < 4; i++) {
        if (vec_push(&v, i * 10) != 1) { ok = 0; break; }
    }
    check(ok, "先正常 push 4 个元素（初始容量刚好用完）");
    check(v.len == 4, "这时候 len 应该是 4");
    check(v.data != NULL, "data 不该是 NULL");

    /* 把现在的样子记下来，待会儿要逐字节比对 */
    size_t len_before = v.len;
    size_t cap_before = v.cap;
    int snapshot[4];
    memcpy(snapshot, v.data, sizeof snapshot);

    /* ---- 第二步：让 realloc 失败，再 push 一个 ---- */
    puts("");
    puts("现在让 realloc 失败，然后 push 第 5 个元素：");
    g_fail_realloc = 1;
    int pushed = vec_push(&v, 999);
    g_fail_realloc = 0;

    check(pushed == 0, "扩容失败时，push 必须返回 0（表示失败）");
    check(v.len == len_before, "扩容失败时，len 不该变");
    check(v.cap == cap_before, "扩容失败时，cap 不该变");
    check(v.data != NULL,
          "扩容失败时，data 不该变成 NULL（这一条要是失败，说明你把 realloc 的"
          "返回值直接赋给了 v->data）");
    check(v.data != NULL && memcmp(snapshot, v.data, sizeof snapshot) == 0,
          "扩容失败时，原来的 4 个元素必须完好无损");

    /* ---- 第三步：恢复正常，确认它还能接着干活 ---- */
    if (v.data != NULL && v.len == len_before) {
        puts("");
        puts("realloc 恢复正常，再 push 一次：");
        check(vec_push(&v, 999) == 1, "恢复之后应该能正常 push");
        check(v.len == len_before + 1, "len 应该变成 5");
        if (v.len == 5) {
            check(v.data[4] == 999, "第 5 个元素应该是刚 push 进去的 999");
            int old_ok = 1;
            for (int i = 0; i < 4; i++) {
                if (v.data[i] != snapshot[i]) old_ok = 0;
            }
            check(old_ok, "扩容成功之后，原来的 4 个元素还得在原来的位置上");
        }
    } else {
        puts("");
        puts("（前面已经出问题了，跳过第三步：继续往下跑只会重复报错）");
    }

    if (v.data != NULL) vec_free(&v);

    puts("");
    printf("__RESULT__ pass=%d fail=%d\n", g_pass, g_fail);
    fflush(stdout);
    return g_fail == 0 ? 0 : 1;
}
