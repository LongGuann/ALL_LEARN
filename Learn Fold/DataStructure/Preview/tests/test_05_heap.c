/* ============================================================
 * 05 · 小顶堆测试台
 *
 * 覆盖上浮/下沉、pop 有序、建堆、堆排序、Top-K、随机对照。
 * 运行：
 *   gcc -std=c11 -O2 -Wall -Wextra -Wpedantic -o /tmp/t05 tests/test_05_heap.c
 *   /tmp/t05
 * 含 ASan：
 *   bash tests/run_tests.sh 05
 * ============================================================ */
#define DS_NO_MAIN
#include "../examples/05_heap.c"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int g_pass = 0;
static int g_fail = 0;

static void check(int cond, const char *what)
{
    if (cond) {
        g_pass++;
    } else {
        g_fail++;
        printf("  [失败] %s\n", what);
    }
}

static int cmp_int(const void *a, const void *b)
{
    int x = *(const int *)a;
    int y = *(const int *)b;
    return (x > y) - (x < y);
}

/* 检查堆性质：每个父节点 <= 它的孩子。 */
static int heap_ok(const MinHeap *h)
{
    for (size_t i = 1; i < h->len; i++) {
        size_t parent = (i - 1) / 2;
        if (h->data[parent] > h->data[i]) {
            return 0;
        }
    }
    return 1;
}

static void test_empty(void)
{
    puts("空堆");
    MinHeap h;
    heap_init(&h);
    check(h.data == NULL && h.len == 0 && h.cap == 0, "init 归零");
    check(heap_len(&h) == 0, "len=0");

    int out = 12345;
    check(heap_pop(&h, &out) == -1, "空堆 pop 失败");
    check(out == 12345, "空堆 pop 不改 out");
    check(heap_peek(&h, &out) == -1, "空堆 peek 失败");
    check(out == 12345, "空堆 peek 不改 out");

    heap_free(&h);
    check(h.data == NULL && h.len == 0 && h.cap == 0, "free 归零");
}

static void test_push_pop(void)
{
    puts("push / pop / 堆性质");
    MinHeap h;
    heap_init(&h);

    int values[] = { 5, 3, 8, 1, 9, 2, 7, 0, -5, 100 };
    size_t n = sizeof values / sizeof values[0];
    for (size_t i = 0; i < n; i++) {
        check(heap_push(&h, values[i]) == 0, "push 应该成功");
        check(heap_len(&h) == i + 1, "len 每次加 1");
        check(heap_ok(&h), "每次 push 后必须满足堆性质");
    }

    int out = 0;
    check(heap_peek(&h, &out) == 0 && out == -5, "peek 是最小值 -5");
    check(heap_len(&h) == n, "peek 不改变 len");

    int sorted[16];
    memcpy(sorted, values, n * sizeof *sorted);
    qsort(sorted, n, sizeof *sorted, cmp_int);

    for (size_t i = 0; i < n; i++) {
        check(heap_pop(&h, &out) == 0, "pop 应该成功");
        check(out == sorted[i], "pop 必须按升序");
        check(heap_ok(&h), "每次 pop 后必须满足堆性质");
    }
    check(heap_len(&h) == 0, "全部 pop 后 len=0");
    check(heap_pop(&h, &out) == -1, "空堆再 pop 失败");

    /* 重复值 */
    for (int i = 0; i < 10; i++) {
        heap_push(&h, 7);
    }
    for (int i = 0; i < 10; i++) {
        check(heap_pop(&h, &out) == 0 && out == 7, "重复值 pop 都是 7");
    }

    heap_free(&h);
}

static void test_build(void)
{
    puts("heap_build");
    MinHeap h;
    heap_init(&h);

    check(heap_build(&h, NULL, 0) == 0, "空数组建堆成功");
    check(h.data == NULL && h.len == 0 && h.cap == 0, "空数组建堆后为空");

    int one[] = { 42 };
    check(heap_build(&h, one, 1) == 0, "单元素建堆成功");
    check(h.len == 1 && h.data[0] == 42, "单元素内容正确");

    int raw[] = { 9, 8, 7, 6, 5, 4, 3, 2, 1, 0 };
    check(heap_build(&h, raw, 10) == 0, "10 个元素建堆成功");
    check(h.len == 10, "建堆后 len=10");
    check(heap_ok(&h), "建堆结果必须满足堆性质");

    int out = 0;
    for (int i = 0; i < 10; i++) {
        check(heap_pop(&h, &out) == 0 && out == i, "建堆后 pop 升序");
    }

    int more[] = { 3, 1, 4, 1, 5, 9, 2, 6 };
    heap_build(&h, more, 8);
    check(h.len == 8 && heap_ok(&h), "第二次建堆替换旧内容");
    check(heap_pop(&h, &out) == 0 && out == 1, "第二次建堆 pop 最小值 1");

    /* arr = NULL 但 n > 0：失败且旧堆不变 */
    size_t before_len = h.len;
    check(heap_build(&h, NULL, 5) == -1, "arr=NULL n>0 应该失败");
    check(h.len == before_len && heap_ok(&h), "失败建堆不能破坏旧堆");

    /* 用堆自己的 data 作为输入（别名） */
    MinHeap alias;
    heap_init(&alias);
    int vals[] = { 5, 1, 4, 2, 3 };
    heap_build(&alias, vals, 5);
    check(heap_build(&alias, alias.data, alias.len) == 0,
          "用自身 data 重建堆应该成功");
    check(alias.len == 5 && heap_ok(&alias), "别名重建后堆性质正确");

    heap_free(&alias);
    heap_free(&h);
}

static void test_heap_sort(void)
{
    puts("heap_sort");
    int empty[1] = { 0 };
    heap_sort(empty, 0);
    heap_sort(empty, 1);
    check(empty[0] == 0, "0/1 个元素不改变数组");

    int a[] = { 42, -7, 0, 99, -100, 5, 5, 33 };
    size_t n = sizeof a / sizeof a[0];
    int want[8];
    memcpy(want, a, sizeof a);
    qsort(want, n, sizeof *want, cmp_int);
    heap_sort(a, n);
    check(memcmp(a, want, sizeof a) == 0, "堆排序结果与 qsort 一致");

    /* 1000 个随机数 */
    enum { N = 1000 };
    int *r = malloc(N * sizeof *r);
    int *w = malloc(N * sizeof *w);
    if (!r || !w) {
        check(0, "malloc 失败");
        free(r);
        free(w);
        return;
    }
    uint32_t seed = 0x55aa55aau;
    for (int i = 0; i < N; i++) {
        seed = seed * 1664525u + 1013904223u;
        r[i] = (int)(seed % 20001u) - 10000;
    }
    memcpy(w, r, N * sizeof *w);
    qsort(w, N, sizeof *w, cmp_int);
    heap_sort(r, N);
    check(memcmp(r, w, N * sizeof *r) == 0, "1000 个随机数堆排序正确");

    /* 已经有序 / 逆序 */
    for (int i = 0; i < N; i++) r[i] = i;
    heap_sort(r, N);
    for (int i = 0; i < N; i++) {
        if (r[i] != i) {
            check(0, "升序数组堆排序后应保持升序");
            break;
        }
        if (i == N - 1) check(1, "升序数组堆排序后应保持升序");
    }

    free(r);
    free(w);
}

static void test_top_k(void)
{
    puts("top_k_largest");
    int a[] = { 17, 3, 99, 42, 8, 56, 23, 71, 5, 88, 34, 60 };
    size_t n = sizeof a / sizeof a[0];
    int out[12];

    check(top_k_largest(a, n, 5, out) == 0, "k=5 成功");
    int want5[] = { 56, 60, 71, 88, 99 };
    check(memcmp(out, want5, sizeof want5) == 0, "最大的 5 个正确");

    check(top_k_largest(a, n, 1, out) == 0 && out[0] == 99,
          "k=1 得到最大值");
    check(top_k_largest(a, n, n, out) == 0, "k=n 成功");
    int all[12];
    memcpy(all, a, sizeof a);
    qsort(all, n, sizeof *all, cmp_int);
    check(memcmp(out, all, sizeof a) == 0, "k=n 得到全部升序");

    check(top_k_largest(a, n, 0, out) == -1, "k=0 失败");
    check(top_k_largest(a, n, n + 1, out) == -1, "k>n 失败");
    check(top_k_largest(NULL, n, 3, out) == -1, "a=NULL 失败");
    check(top_k_largest(a, n, 3, NULL) == -1, "out=NULL 失败");
}

static void test_random(void)
{
    puts("随机 push/pop vs 模型");
    enum { STEPS = 20000, MAXN = 512 };
    int model[MAXN];
    size_t mlen = 0;
    MinHeap h;
    heap_init(&h);

    uint32_t seed = 0xcafebabeu;
    for (int step = 0; step < STEPS; step++) {
        seed = seed * 1103515245u + 12345u;
        unsigned op = (seed >> 16) % 3u;
        int val = (int)(seed % 2001u) - 1000;

        if (op < 2 || mlen == 0) {
            if (mlen >= MAXN) {
                continue;
            }
            if (heap_push(&h, val) != 0) {
                g_fail++;
                printf("  [失败] 第 %d 步 push\n", step);
                break;
            }
            model[mlen++] = val;
        } else {
            int out = 0;
            size_t minidx = 0;
            for (size_t i = 1; i < mlen; i++) {
                if (model[i] < model[minidx]) {
                    minidx = i;
                }
            }
            int want = model[minidx];
            model[minidx] = model[mlen - 1];
            mlen--;

            if (heap_pop(&h, &out) != 0 || out != want) {
                g_fail++;
                printf("  [失败] 第 %d 步 pop 期望 %d，实际 %d\n",
                       step, want, out);
                break;
            }
        }

        if (h.len != mlen || !heap_ok(&h)) {
            g_fail++;
            printf("  [失败] 第 %d 步 len 或堆性质不一致\n", step);
            break;
        }
    }
    check(h.len == mlen, "随机操作后 len 一致");
    check(heap_ok(&h), "随机操作后堆性质正确");

    heap_free(&h);
}

int main(void)
{
    puts("========== 小顶堆测试台 ==========");
    test_empty();
    test_push_pop();
    test_build();
    test_heap_sort();
    test_top_k();
    test_random();

    printf("\n__RESULT__ pass=%d fail=%d\n", g_pass, g_fail);
    return g_fail ? 1 : 0;
}
