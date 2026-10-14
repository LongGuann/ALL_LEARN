/* ============================================================
 * 练习 1 的测试台
 *
 * 由 tools/check.py 编译运行；也可以手工跑：
 *   cd Preview
 *   gcc -O2 -Wall -Wextra -DTEST_NO_MAIN -I exercises -o /tmp/h1 tools/harness/harness_ex1.c
 *   /tmp/h1
 * ============================================================ */
#include <stddef.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "ex1_callback.c"       /* 你的实现 */

static int g_pass = 0, g_fail = 0;

static void check(int cond, const char *what) {
    if (cond) {
        g_pass++;
    } else {
        g_fail++;
        printf("  [失败] %s\n", what);
    }
}

/* ------------------- 测试用的回调们 ------------------- */
static int keep_vowel(char c) {
    return c == 'a' || c == 'e' || c == 'i' || c == 'o' || c == 'u';
}
static int keep_digit(char c) { return c >= '0' && c <= '9'; }
static int keep_all(char c)   { (void)c; return 1; }
static int keep_none(char c)  { (void)c; return 0; }

static int fn_double(int x) { return x * 2; }
static int fn_plus1(int x)  { return x + 1; }
static int fn_negate(int x) { return -x; }

static int pred_upper(char c) { return c >= 'A' && c <= 'Z'; }
static int pred_true(char c)  { (void)c; return 1; }
static int pred_false(char c) { (void)c; return 0; }

/* ------------------- 小工具 ------------------- */
static void expect_str(const char *got, const char *want, const char *what) {
    if (strcmp(got, want) == 0) {
        g_pass++;
    } else {
        g_fail++;
        printf("  [失败] %s\n         期望 \"%s\"，实际 \"%s\"\n", what, want, got);
    }
}

static int abs_i(int x) { return x < 0 ? -x : x; }

/* ============================================================
 * 任务 A：filter_chars
 * ============================================================ */
static void test_filter_chars(void) {
    puts("任务 A · filter_chars");

    /* dst 先全部填成哨兵值：这样学生要是忘了补 '\0'，立刻就能发现 */
    char dst[64];

    {   /* 挑元音 */
        memset(dst, 0x7F, sizeof dst);
        size_t n = filter_chars(dst, "Hello World", keep_vowel);
        expect_str(dst, "eoo", "从 \"Hello World\" 里挑元音");
        check(n == 3, "返回值应该是 3（挑出来的字符个数）");
        check(dst[n] == '\0', "结果末尾必须有 '\\0'（而且要在第 n 个位置）");
    }
    {   /* 挑数字 */
        memset(dst, 0x7F, sizeof dst);
        size_t n = filter_chars(dst, "a1b2c3", keep_digit);
        expect_str(dst, "123", "从 \"a1b2c3\" 里挑数字");
        check(n == 3, "返回值应该是 3");
    }
    {   /* 全都要 */
        memset(dst, 0x7F, sizeof dst);
        size_t n = filter_chars(dst, "abc", keep_all);
        expect_str(dst, "abc", "全都要时，应该原样复制一场");
        check(n == 3, "返回值应该是 3");
    }
    {   /* 一个都不要 */
        memset(dst, 0x7F, sizeof dst);
        size_t n = filter_chars(dst, "abc", keep_none);
        check(n == 0, "一个都不要时，返回值应该是 0");
        check(dst[0] == '\0', "一个都没挑出来时，dst[0] 也必须是 '\\0'");
    }
    {   /* 空串 */
        memset(dst, 0x7F, sizeof dst);
        size_t n = filter_chars(dst, "", keep_all);
        check(n == 0, "空串应该返回 0");
        check(dst[0] == '\0', "空串时 dst[0] 必须是 '\\0'");
    }
    puts("");
}

/* ============================================================
 * 任务 B：map_ints
 * ============================================================ */
static void test_map_ints(void) {
    puts("任务 B · map_ints");

    {
        int a[] = { 1, 2, 3 };
        map_ints(a, 3, fn_double);
        check(a[0] == 2 && a[1] == 4 && a[2] == 6, "{1,2,3} 每个乘 2 应该得到 {2,4,6}");
    }
    {
        int a[] = { -1, 2, -3 };
        map_ints(a, 3, fn_negate);
        check(a[0] == 1 && a[1] == -2 && a[2] == 3, "{-1,2,-3} 取反应该得到 {1,-2,3}");
    }
    {
        int a[] = { 5 };
        map_ints(a, 1, fn_plus1);
        check(a[0] == 6, "只有 1 个元素时也要处理到（注意别写成 n-1）");
    }
    {
        int a[] = { 42 };
        map_ints(a, 0, fn_double);
        check(a[0] == 42, "n == 0 时一个都不该动");
    }
    puts("");
}

/* ============================================================
 * 任务 C：cmp_by_abs
 * ============================================================ */
static void test_cmp_by_abs(void) {
    puts("任务 C · cmp_by_abs");

    {   /* 先直接验比较器的符号约定 */
        int big_abs = -5, small_abs = 3;
        /* abs(-5) = 5，abs(3) = 3。按绝对值从小到大排，3 要排在前面。
         * 而这里第一个参数是 -5，它是"该排后面"的那个 ——
         * 所以比较器必须返回**正数**（正数表示"前者排后面"）。*/
        check(cmp_by_abs(&big_abs, &small_abs) > 0,
              "cmp_by_abs(-5, 3) 应该返回正数（绝对值大的排后面）");
        check(cmp_by_abs(&small_abs, &big_abs) < 0,
              "cmp_by_abs(3, -5) 应该返回负数（绝对值小的排前面）");
    }
    {
        int a = -7, b = 7;
        check(cmp_by_abs(&a, &b) == 0, "绝对值相等时应该返回 0");
    }
    {
        int a = 4, b = 4;
        check(cmp_by_abs(&a, &b) == 0, "两个数相同时应该返回 0");
    }

    {   /* 再真的排一次序 */
        int a[] = { 3, -1, 2, -4, 0 };
        size_t n = sizeof a / sizeof a[0];
        qsort(a, n, sizeof a[0], cmp_by_abs);

        int ok_order = 1;
        for (size_t i = 1; i < n; i++) {
            if (abs_i(a[i - 1]) > abs_i(a[i])) ok_order = 0;
        }
        check(ok_order, "排序之后，绝对值应该是不递减的");

        int sorted_abs[5], want_abs[5] = { 0, 1, 2, 3, 4 };
        for (size_t i = 0; i < n; i++) sorted_abs[i] = abs_i(a[i]);
        check(memcmp(sorted_abs, want_abs, sizeof want_abs) == 0,
              "排序结果的绝对值序列应该是 0,1,2,3,4");

        int sum = 0;
        for (size_t i = 0; i < n; i++) sum += a[i];
        check(sum == 0, "排序不应该弄丢或弄多元素（{3,-1,2,-4,0} 的和是 0）");
    }
    puts("");
}

/* ============================================================
 * 任务 D：count_if
 * ============================================================ */
static void test_count_if(void) {
    puts("任务 D · count_if");

    check(count_if("aAbB", pred_upper) == 2, "\"aAbB\" 里有 2 个大写字母");
    check(count_if("abc", pred_true) == 3, "全都满足时应该数到 3");
    check(count_if("abc", pred_false) == 0, "全都不满足时应该数到 0");
    check(count_if("", pred_true) == 0, "空串应该返回 0");
    check(count_if("XyZ", pred_upper) == 2, "\"XyZ\" 里有 2 个大写字母");
    puts("");
}

int main(void) {
    puts("========== 练习 1 · 函数与回调 ==========\n");
    test_filter_chars();
    test_map_ints();
    test_cmp_by_abs();
    test_count_if();

    printf("__RESULT__ pass=%d fail=%d\n", g_pass, g_fail);
    /* 显式冲刷 stdout：ASan 在退出时报告问题会直接 _exit，
     * 不冲刷的话缓冲区里的输出就丢了（管道/文件是块缓冲）。*/
    fflush(stdout);
    return g_fail == 0 ? 0 : 1;
}
