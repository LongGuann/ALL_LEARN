/* ============================================================
 * 练习 5 的测试台（综合挑战）
 *
 * 手工跑：
 *   cd Preview
 *   gcc -O2 -Wall -Wextra -DTEST_NO_MAIN -I exercises -o /tmp/h5 tools/harness/harness_ex5.c
 *   /tmp/h5
 *
 * 建议再加一道保险（check.py 的 --asan 会自动做）：
 *   gcc -O1 -g -fsanitize=address,undefined -DTEST_NO_MAIN -I exercises \
 *       -o /tmp/h5a tools/harness/harness_ex5.c && /tmp/h5a
 * ============================================================ */
#include <stddef.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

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

static int cmp_asc(const void *a, const void *b) {
    int x = *(const int *)a;
    int y = *(const int *)b;
    return (x > y) - (x < y);
}

static int is_even(int x) { return x % 2 == 0; }
static int is_negative(int x) { return x < 0; }

int main(void) {
    puts("========== 练习 5 · 综合挑战 ==========\n");

    /* ---------------- 任务 A：初始化 ---------------- */
    puts("任务 A · vec_init");

    IntVec v;
    memset(&v, 0x7F, sizeof v);         /* 先塞垃圾，确保 init 真的在做事 */
    check(vec_init(&v, 4) == 1, "vec_init(&v, 4) 应该返回 1（成功）");
    check(v.data != NULL, "init 之后 data 不该是 NULL");
    check(v.len == 0, "init 之后 len 应该是 0");
    check(v.cap >= 4, "init 之后 cap 至少是 4");

    /* 关键的一道闸：init 还没写好的话，后面的测试完全没有意义 ——
     * v.data 还是垃圾值，接着往下跑就是"对野指针解引用"，直接段错误。
     * 报一个段错误，不如老老实实告诉你"先把任务 A 写完"。*/
    if (v.data == NULL || v.len != 0) {
        puts("");
        puts("  vec_init 还没有正确实现，后面的测试没法进行。");
        puts("  先把任务 A 写完：申请能放 cap 个 int 的内存、len 归零、cap 记好，");
        puts("  成功返回 1，malloc 失败返回 0。");
        puts("");
        printf("__RESULT__ pass=%d fail=%d\n", g_pass, g_fail + 1);
        fflush(stdout);
        return 1;
    }
    puts("");

    /* ---------------- 任务 B：push 与自动扩容 ---------------- */
    puts("任务 B · vec_push（含自动扩容）");

    {
        int bad_at = -1;
        for (int i = 0; i < 1000; i++) {
            if (vec_push(&v, i) != 1) { bad_at = i; break; }
        }
        if (bad_at < 0) {
            g_pass++;
        } else {
            g_fail++;
            printf("  [失败] 第 %d 次 push 失败了（前 %d 次是好的）\n", bad_at, bad_at);
        }
    }
    check(v.len == 1000, "push 1000 次之后 len 应该正好是 1000");
    check(v.cap >= 1000, "cap 必须长到装得下 1000 个元素");
    check(v.cap < 100000, "cap 不要把扩容做得太夸张（50000 以内比较合理）");

    {
        int bad_at = -1;
        for (int i = 0; i < 1000; i++) {
            if (v.data[i] != i) { bad_at = i; break; }
        }
        if (bad_at < 0) {
            g_pass++;
        } else {
            g_fail++;
            printf("  [失败] data[%d] 应该是 %d，实际是 %d —— 扩容过程把数据弄坏了\n",
                   bad_at, bad_at, v.data[bad_at]);
        }
    }
    puts("");

    /* ---------------- 任务 D：递归求和 ---------------- */
    puts("任务 D · vec_sum_rec");
    check(vec_sum_rec(&v) == 499500L, "0 + 1 + ... + 999 = 499500");
    puts("");

    /* ---------------- 任务 E：回调统计 ---------------- */
    puts("任务 E · vec_count_if");
    check(vec_count_if(&v, is_even) == 500, "0..999 里有 500 个偶数");
    check(vec_count_if(&v, is_negative) == 0, "里面没有负数");
    puts("");

    /* ---------------- 任务 F：排序 ---------------- */
    puts("任务 F · vec_sort");

    /* 把顺序打乱（乘 7 取模 1000 是个置换，元素一个不多一个不少） */
    for (int i = 0; i < 1000; i++) v.data[i] = (i * 7) % 1000;
    long sum_before = 0;
    for (size_t i = 0; i < v.len; i++) sum_before += v.data[i];

    vec_sort(&v, cmp_asc);

    {
        int bad_at = -1;
        for (size_t i = 1; i < v.len; i++) {
            if (v.data[i - 1] > v.data[i]) { bad_at = (int)i; break; }
        }
        if (bad_at < 0) {
            g_pass++;
        } else {
            g_fail++;
            printf("  [失败] 排序后第 %d 个元素比前一个小（data[%d]=%d > data[%d]=%d）\n",
                   bad_at, bad_at - 1, v.data[bad_at - 1], bad_at, v.data[bad_at]);
        }
    }
    check(v.len == 1000, "排序不该改变元素个数");

    {
        long sum_after = 0;
        for (size_t i = 0; i < v.len; i++) sum_after += v.data[i];
        check(sum_after == sum_before, "排序不该弄丢或弄多元素（元素总和应该不变）");
    }
    puts("");

    /* ---------------- 任务 C：释放 ---------------- */
    puts("任务 C · vec_free");
    vec_free(&v);
    check(v.data == NULL, "vec_free 之后 data 应该被置成 NULL");
    check(v.len == 0, "vec_free 之后 len 应该归零");
    check(v.cap == 0, "vec_free 之后 cap 应该归零");
    puts("");

    /* ---------------- 边界：空向量 ---------------- */
    puts("边界情况 · 空向量");

    IntVec empty;
    memset(&empty, 0x7F, sizeof empty);
    check(vec_init(&empty, 0) == 1, "cap 传 0 也要能初始化成功（自己决定最小容量）");
    /* 说明：这里只 init 一次。再 init 一次会把前面申请的内存覆盖掉 —— 
     * 那是测试台自己的 bug，会让 ASan 报泄漏，冤枉你。*/
    check(vec_sum_rec(&empty) == 0, "空向量的和是 0");
    check(vec_count_if(&empty, is_even) == 0, "空向量里满足条件的个数是 0");
    vec_sort(&empty, cmp_asc);
    check(empty.len == 0, "空向量排序后还是空的（而且不该崩）");
    check(vec_push(&empty, 42) == 1, "空向量也能 push 第一个元素");
    check(empty.len == 1 && empty.data[0] == 42, "push 进去的就是 42");
    vec_free(&empty);
    puts("");

    /* ---------------- 大规模：把扩容路径走深一点 ---------------- */
    puts("大规模 · 50000 个元素");

    IntVec big;
    memset(&big, 0x7F, sizeof big);
    check(vec_init(&big, 1) == 1, "初始容量给 1 也要能用");
    {
        int bad_at = -1;
        for (int i = 0; i < 50000; i++) {
            if (vec_push(&big, i) != 1) { bad_at = i; break; }
        }
        if (bad_at < 0) {
            g_pass++;
        } else {
            g_fail++;
            printf("  [失败] 第 %d 次 push 失败了\n", bad_at);
        }
    }
    check(big.len == 50000, "len 应该是 50000");
    check(big.cap >= 50000, "cap 必须长到 50000 以上");
    {
        int bad_at = -1;
        for (int i = 0; i < 50000; i++) {
            if (big.data[i] != i) { bad_at = i; break; }
        }
        if (bad_at < 0) {
            g_pass++;
        } else {
            g_fail++;
            printf("  [失败] data[%d] 应该是 %d，实际是 %d\n", bad_at, bad_at, big.data[bad_at]);
        }
    }
    check(vec_sum_rec(&big) == 1249975000L, "0 + 1 + ... + 49999 = 1249975000");
    vec_free(&big);
    puts("");

    printf("__RESULT__ pass=%d fail=%d\n", g_pass, g_fail);
    /* 显式冲刷 stdout：ASan 在退出时报告问题会直接 _exit，
     * 不冲刷的话缓冲区里的输出就丢了（管道/文件是块缓冲）。*/
    fflush(stdout);
    return g_fail == 0 ? 0 : 1;
}
