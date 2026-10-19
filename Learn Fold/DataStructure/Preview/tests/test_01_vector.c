/* ============================================================
 * 01 · 顺序表测试台
 *
 * 它直接 #include 示例实现，把每个边界都跑一遍。
 * 手工运行：
 *   gcc -std=c11 -O2 -Wall -Wextra -Wpedantic -DTEST_NO_MAIN \
 *       -o /tmp/t01 tests/test_01_vector.c && /tmp/t01
 *
 * 一键运行（含 ASan）：
 *   bash tests/run_tests.sh 01
 * ============================================================ */
#define DS_NO_MAIN
#include "../examples/01_vector.c"

#include <stdio.h>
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

static void check_len(const IntVector *v, size_t want, const char *what)
{
    if (v->len == want) {
        g_pass++;
    } else {
        g_fail++;
        printf("  [失败] %s（len 期望 %zu，实际 %zu）\n", what, want, v->len);
    }
}

static void check_values(const IntVector *v, const int *want, size_t n,
                         const char *what)
{
    if (v->len != n) {
        g_fail++;
        printf("  [失败] %s（len 期望 %zu，实际 %zu）\n", what, n, v->len);
        return;
    }
    for (size_t i = 0; i < n; i++) {
        if (v->data[i] != want[i]) {
            g_fail++;
            printf("  [失败] %s：下标 %zu 期望 %d，实际 %d\n",
                   what, i, want[i], v->data[i]);
            return;
        }
    }
    g_pass++;
}

static void test_empty_and_push(void)
{
    puts("空表 / push / 扩容");
    IntVector v;
    vec_init(&v);
    check(v.data == NULL, "init 之后 data 应该是 NULL");
    check_len(&v, 0, "init 之后 len 应该是 0");
    check(v.cap == 0, "init 之后 cap 应该是 0");

    for (int i = 0; i < 1000; i++) {
        check(vec_push(&v, i * 3) == 0, "push 应该成功");
        check_len(&v, (size_t)i + 1, "push 之后 len 应该加 1");
        check(v.cap >= v.len, "cap 必须始终 >= len");
    }
    check(v.data != NULL, "有过元素之后 data 不该是 NULL");
    for (size_t i = 0; i < v.len; i++) {
        if (v.data[i] != (int)i * 3) {
            g_fail++;
            printf("  [失败] push 后下标 %zu 的值不对\n", i);
            break;
        }
        if (i + 1 == v.len) {
            g_pass++;
        }
    }
    vec_free(&v);
    check(v.data == NULL && v.len == 0 && v.cap == 0,
          "free 之后必须把 data/len/cap 全部归零");
}

static void test_get_and_find(void)
{
    puts("get / find / 边界");
    IntVector v;
    vec_init(&v);
    for (int i = 0; i < 5; i++) {
        vec_push(&v, i + 10);          /* 10 11 12 13 14 */
    }

    int out = -1;
    check(vec_get(&v, 0, &out) == 0 && out == 10, "get(0) 应该拿到 10");
    check(vec_get(&v, 4, &out) == 0 && out == 14, "get(4) 应该拿到 14");

    out = -12345;
    check(vec_get(&v, 5, &out) == -1, "get(len) 应该失败");
    check(out == -12345, "get 失败时不该改动 out");
    check(vec_get(&v, (size_t)-1, &out) == -1, "get(SIZE_MAX) 应该失败");
    check(out == -12345, "get 失败时 out 还是不该动");

    check(vec_find(&v, 10) == 0, "find(10) 应该是下标 0");
    check(vec_find(&v, 14) == 4, "find(14) 应该是下标 4");
    check(vec_find(&v, 99) == v.len, "找不到时应该返回 len");

    vec_push(&v, 12);                  /* 10 11 12 13 14 12 */
    check(vec_find(&v, 12) == 2, "有重复时应该返回第一个下标");

    vec_free(&v);
}

static void test_insert(void)
{
    puts("insert");
    IntVector v;
    vec_init(&v);

    check(vec_insert(&v, 0, 7) == 0, "空表 insert(0) 应该成功");
    check_values(&v, (int[]){ 7 }, 1, "空表插入后的内容");

    check(vec_insert(&v, 1, 9) == 0, "insert(len) 等价于尾插");
    int after_tail[] = { 7, 9 };
    check_values(&v, after_tail, 2, "尾插后的内容");

    check(vec_insert(&v, 0, 5) == 0, "头插应该成功");
    int after_head[] = { 5, 7, 9 };
    check_values(&v, after_head, 3, "头插后的内容");

    check(vec_insert(&v, 2, 8) == 0, "中间插入应该成功");
    int after_mid[] = { 5, 7, 8, 9 };
    check_values(&v, after_mid, 4, "中间插入后的内容");

    check(vec_insert(&v, 5, 100) == -1, "insert(len + 1) 应该失败");
    check_values(&v, after_mid, 4, "失败之后内容不能变");

    /* 连续头插，专门测搬移方向 */
    for (int i = 0; i < 100; i++) {
        check(vec_insert(&v, 0, -i) == 0, "连续头插应该成功");
    }
    check_len(&v, 104, "连续头插后的 len");
    check(v.data[0] == -99 && v.data[99] == 0 && v.data[103] == 9,
          "连续头插后首尾元素应该对");

    vec_free(&v);
}

static void test_remove(void)
{
    puts("remove");
    IntVector v;
    vec_init(&v);
    check(vec_remove(&v, 0) == -1, "空表 remove(0) 应该失败");

    for (int i = 1; i <= 5; i++) {
        vec_push(&v, i);               /* 1 2 3 4 5 */
    }
    check(vec_remove(&v, 0) == 0, "删除头应该成功");
    int a[] = { 2, 3, 4, 5 };
    check_values(&v, a, 4, "删除头之后");

    check(vec_remove(&v, 2) == 0, "删除中间应该成功");
    int b[] = { 2, 3, 5 };
    check_values(&v, b, 3, "删除中间之后");

    check(vec_remove(&v, 2) == 0, "删除最后一个应该成功");
    int c[] = { 2, 3 };
    check_values(&v, c, 2, "删除最后一个之后");

    check(vec_remove(&v, 2) == -1, "remove(len) 应该失败");
    check_values(&v, c, 2, "失败的 remove 不能改内容");

    check(vec_remove(&v, 0) == 0, "删到剩一个");
    check(vec_remove(&v, 0) == 0, "删空");
    check_len(&v, 0, "删空之后 len 是 0");
    check(vec_remove(&v, 0) == -1, "空表再删应该失败");

    vec_free(&v);
}

static void test_reserve(void)
{
    puts("reserve");
    IntVector v;
    vec_init(&v);
    for (int i = 0; i < 10; i++) {
        vec_push(&v, i);
    }
    size_t before_cap = v.cap;
    int before[10];
    memcpy(before, v.data, sizeof before);

    check(vec_reserve(&v, 5) == 0, "reserve 小于当前容量应该成功");
    check(v.cap == before_cap, "reserve 小于当前容量不该缩容");
    check_values(&v, before, 10, "reserve 之后内容不变");

    check(vec_reserve(&v, 1000) == 0, "reserve(1000) 应该成功");
    check(v.cap >= 1000, "reserve 之后 cap 应该至少是 1000");
    check_values(&v, before, 10, "大 reserve 之后内容不变");

    check(vec_reserve(&v, 0) == 0, "reserve(0) 应该成功且不动");
    check(v.cap >= 1000, "reserve(0) 不该缩容");

    vec_free(&v);
}

static void test_random_against_model(void)
{
    puts("随机操作 vs 数组模型");
    enum { MODEL_MAX = 512, STEPS = 20000 };
    int model[MODEL_MAX];
    size_t mlen = 0;
    IntVector v;
    vec_init(&v);

    uint32_t seed = 0x12345678u;
    for (int step = 0; step < STEPS; step++) {
        seed = seed * 1103515245u + 12345u;
        unsigned op = (seed >> 16) % 3u;
        int val = (int)(seed % 2001u) - 1000;

        if (op == 0 && mlen < MODEL_MAX) {
            if (vec_push(&v, val) != 0) {
                g_fail++;
                printf("  [失败] 第 %d 步 push 失败\n", step);
                break;
            }
            model[mlen++] = val;
        } else if (op == 1 && mlen < MODEL_MAX) {
            size_t idx = (seed >> 8) % (mlen + 1);
            if (vec_insert(&v, idx, val) != 0) {
                g_fail++;
                printf("  [失败] 第 %d 步 insert(%zu) 失败\n", step, idx);
                break;
            }
            memmove(model + idx + 1, model + idx,
                    (mlen - idx) * sizeof *model);
            model[idx] = val;
            mlen++;
        } else if (op == 2 && mlen > 0) {
            size_t idx = (seed >> 8) % mlen;
            if (vec_remove(&v, idx) != 0) {
                g_fail++;
                printf("  [失败] 第 %d 步 remove(%zu) 失败\n", step, idx);
                break;
            }
            memmove(model + idx, model + idx + 1,
                    (mlen - idx - 1) * sizeof *model);
            mlen--;
        }

        if (v.len != mlen) {
            g_fail++;
            printf("  [失败] 第 %d 步 len 不一致：模型 %zu，实现 %zu\n",
                   step, mlen, v.len);
            break;
        }
        if (mlen > 0 && memcmp(v.data, model, mlen * sizeof *model) != 0) {
            g_fail++;
            printf("  [失败] 第 %d 步内容不一致\n", step);
            break;
        }
    }
    check(v.len == mlen, "随机操作结束后 len 与模型一致");
    check(mlen == 0 || memcmp(v.data, model, mlen * sizeof *model) == 0,
          "随机操作结束后内容与模型一致");
    vec_free(&v);
}

static void test_bsearch_and_qsort(void)
{
    puts("二分查找 / qsort 比较器");
    IntVector v;
    vec_init(&v);
    for (int i = 0; i < 100; i += 2) {
        vec_push(&v, i);
    }
    for (int i = 0; i < 100; i += 2) {
        size_t idx = vec_bsearch(&v, i);
        if (idx != (size_t)i / 2) {
            g_fail++;
            printf("  [失败] 二分查找 %d 得到下标 %zu，期望 %d\n",
                   i, idx, i / 2);
            vec_free(&v);
            return;
        }
    }
    check(vec_bsearch(&v, 99) == v.len, "二分查找不存在的 99 应该返回 len");
    check(vec_bsearch(&v, -1) == v.len, "二分查找不存在的 -1 应该返回 len");

    int raw[] = { 5, -3, 9, 0, -3, 100, 7 };
    IntVector r;
    vec_init(&r);
    for (size_t i = 0; i < sizeof raw / sizeof raw[0]; i++) {
        vec_push(&r, raw[i]);
    }
    qsort(r.data, r.len, sizeof *r.data, cmp_int_asc);
    int want[] = { -3, -3, 0, 5, 7, 9, 100 };
    check_values(&r, want, sizeof want / sizeof want[0], "qsort 升序结果");

    vec_free(&r);
    vec_free(&v);
}

int main(void)
{
    puts("========== 顺序表测试台 ==========");
    test_empty_and_push();
    test_get_and_find();
    test_insert();
    test_remove();
    test_reserve();
    test_random_against_model();
    test_bsearch_and_qsort();

    printf("\n__RESULT__ pass=%d fail=%d\n", g_pass, g_fail);
    return g_fail ? 1 : 0;
}
