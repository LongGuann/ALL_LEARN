/* ============================================================
 * 练习 3 的测试台（行为部分；"有没有真的用递归"由 check.py 扫源码）
 *
 * 手工跑：
 *   cd Preview
 *   gcc -O2 -Wall -Wextra -DTEST_NO_MAIN -I exercises -o /tmp/h3 tools/harness/harness_ex3.c
 *   /tmp/h3
 * ============================================================ */
#include <stddef.h>
#include <stdio.h>
#include <string.h>

#include "ex3_recursion.c"      /* 你的实现 */

static int g_pass = 0, g_fail = 0;

static void check(int cond, const char *what) {
    if (cond) {
        g_pass++;
    } else {
        g_fail++;
        printf("  [失败] %s\n", what);
    }
}

static void test_fact(void) {
    puts("任务 A · fact");
    check(fact(0) == 1,        "fact(0) 应该是 1");
    check(fact(1) == 1,        "fact(1) 应该是 1");
    check(fact(2) == 2,        "fact(2) 应该是 2");
    check(fact(5) == 120,      "fact(5) 应该是 120");
    check(fact(10) == 3628800L, "fact(10) 应该是 3628800");
    check(fact(-1) == 0,       "fact(-1) 应该是 0（非法输入约定返回 0）");
    check(fact(-100) == 0,     "fact(-100) 也应该是 0");
    check(fact(20) == 2432902008176640000L, "fact(20) 应该是 2432902008176640000");
    puts("");
}

static void test_my_strlen(void) {
    puts("任务 B · my_strlen");
    check(my_strlen("") == 0,       "空串长度是 0");
    check(my_strlen("a") == 1,      "\"a\" 长度是 1");
    check(my_strlen("hello") == 5,  "\"hello\" 长度是 5");
    check(my_strlen("hello world") == 11, "\"hello world\" 长度是 11（空格也算）");
    {
        static char big[1001];
        memset(big, 'x', 1000);
        big[1000] = '\0';
        check(my_strlen(big) == 1000, "1000 个字符的串，长度应该是 1000（递归深度 1000 没问题）");
    }
    puts("");
}

static void test_is_palindrome(void) {
    puts("任务 C · is_palindrome");
    check(is_palindrome("") == 1,      "空串算回文");
    check(is_palindrome("a") == 1,     "单个字符算回文");
    check(is_palindrome("aa") == 1,    "\"aa\" 是回文");
    check(is_palindrome("ab") == 0,    "\"ab\" 不是回文");
    check(is_palindrome("level") == 1, "\"level\" 是回文");
    check(is_palindrome("hello") == 0, "\"hello\" 不是回文");
    check(is_palindrome("abba") == 1,  "\"abba\" 是回文");
    check(is_palindrome("abcba") == 1, "\"abcba\" 是回文");
    check(is_palindrome("abca") == 0,  "\"abca\" 不是回文");
    check(is_palindrome("ABBA") == 1,  "大写字母一样要能判断");
    check(is_palindrome("Aa") == 0,    "大小写敏感：\"Aa\" 不算回文");
    check(is_palindrome("racecar") == 1, "\"racecar\" 是回文");
    puts("");
}

static void test_bsearch_rec(void) {
    puts("任务 D · bsearch_rec");

    int arr[] = { 1, 3, 5, 7, 9 };
    check(bsearch_rec(arr, 5, 1) == 0, "在 {1,3,5,7,9} 里找 1，下标是 0");
    check(bsearch_rec(arr, 5, 3) == 1, "找 3，下标是 1");
    check(bsearch_rec(arr, 5, 5) == 2, "找 5，下标是 2");
    check(bsearch_rec(arr, 5, 9) == 4, "找 9（最后一个），下标是 4");
    check(bsearch_rec(arr, 5, 4) == -1, "4 不在数组里，应该返回 -1");
    check(bsearch_rec(arr, 5, 0) == -1, "0 比所有元素都小，应该返回 -1");
    check(bsearch_rec(arr, 5, 10) == -1, "10 比所有元素都大，应该返回 -1");
    check(bsearch_rec(arr, 0, 5) == -1, "空数组（n = 0）必须直接返回 -1，不能去访问元素");

    int one[] = { 5 };
    check(bsearch_rec(one, 1, 5) == 0,  "只有一个元素，找它自己，下标是 0");
    check(bsearch_rec(one, 1, 4) == -1, "只有一个元素，找别的，返回 -1");

    {
        static int big[1000];
        for (int i = 0; i < 1000; i++) big[i] = i * 3;
        check(bsearch_rec(big, 1000, 777) == 259, "1000 个元素里找 777（它是第 259 个，777 = 259*3）");
        check(bsearch_rec(big, 1000, 0) == 0,     "找最小的 0，下标是 0");
        check(bsearch_rec(big, 1000, 2997) == 999, "找最大的 2997，下标是 999");
        check(bsearch_rec(big, 1000, 778) == -1,  "778 不是 3 的倍数，不在数组里");
    }
    {
        int dup[] = { 1, 2, 2, 2, 3 };
        long idx = bsearch_rec(dup, 5, 2);
        check(idx >= 0 && idx < 5 && dup[idx] == 2,
              "有重复元素时，返回任意一个等于目标的下标都算对");
        check(bsearch_rec(dup, 5, 4) == -1, "找不存在的 4，返回 -1");
    }
    puts("");
}

int main(void) {
    puts("========== 练习 3 · 递归 ==========\n");
    test_fact();
    test_my_strlen();
    test_is_palindrome();
    test_bsearch_rec();

    printf("__RESULT__ pass=%d fail=%d\n", g_pass, g_fail);
    /* 显式冲刷 stdout：ASan 在退出时报告问题会直接 _exit，
     * 不冲刷的话缓冲区里的输出就丢了（管道/文件是块缓冲）。*/
    fflush(stdout);
    return g_fail == 0 ? 0 : 1;
}
