/* ============================================================
 * 02 · 链表测试台
 *
 * 直接 #include 示例实现，覆盖所有边界，并用随机操作对照数组模型。
 * 运行：
 *   gcc -std=c11 -O2 -Wall -Wextra -Wpedantic -o /tmp/t02 tests/test_02_list.c
 *   /tmp/t02
 * 含 ASan：
 *   bash tests/run_tests.sh 02
 * ============================================================ */
#define DS_NO_MAIN
#include "../examples/02_list.c"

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

/* 数一遍真实节点。超过 len + 2 说明 len 记错了或者链上有环。 */
static size_t count_nodes(const IntList *l)
{
    size_t n = 0;
    const Node *p = l->head.next;
    while (p && n <= l->len + 2) {
        n++;
        p = p->next;
    }
    return n;
}

static void check_list(const IntList *l, const int *want, size_t n,
                       const char *what)
{
    if (l->len != n) {
        g_fail++;
        printf("  [失败] %s（len 期望 %zu，实际 %zu）\n", what, n, l->len);
        return;
    }
    size_t nodes = count_nodes(l);
    if (nodes != n) {
        g_fail++;
        printf("  [失败] %s（节点数 %zu，len %zu）\n", what, nodes, n);
        return;
    }
    const Node *p = l->head.next;
    for (size_t i = 0; i < n; i++, p = p->next) {
        if (p->value != want[i]) {
            g_fail++;
            printf("  [失败] %s：下标 %zu 期望 %d，实际 %d\n",
                   what, i, want[i], p->value);
            return;
        }
    }
    g_pass++;
}

static void test_empty(void)
{
    puts("空链表 / init / free");
    IntList l;
    list_init(&l);
    check(l.head.next == NULL, "init 之后 head.next 应该是 NULL");
    check(l.len == 0, "init 之后 len 应该是 0");
    check(list_len(&l) == 0, "list_len 空表返回 0");

    int out = 42;
    check(list_get(&l, 0, &out) == -1, "空表 get(0) 应该失败");
    check(out == 42, "get 失败不能改 out");
    check(list_find(&l, 1) == 0, "空表 find 返回 len（0）");
    check(list_remove(&l, 0) == -1, "空表 remove 应该失败");
    check(list_insert(&l, 1, 5) == -1, "空表 insert(1) 应该失败");
    check(l.len == 0 && l.head.next == NULL, "失败操作不能改变链表");

    check(list_reverse(&l) == 0, "空表反转应该成功");
    check(l.len == 0 && l.head.next == NULL, "空表反转后仍然是空");

    list_free(&l);
    check(l.len == 0 && l.head.next == NULL, "free 之后归零");
}

static void test_push(void)
{
    puts("push_front / push_back");
    IntList l;
    list_init(&l);

    for (int i = 1; i <= 5; i++) {
        check(list_push_front(&l, i) == 0, "push_front 应该成功");
    }
    int a[] = { 5, 4, 3, 2, 1 };
    check_list(&l, a, 5, "头插 1..5");

    for (int i = 6; i <= 10; i++) {
        check(list_push_back(&l, i) == 0, "push_back 应该成功");
    }
    int b[] = { 5, 4, 3, 2, 1, 6, 7, 8, 9, 10 };
    check_list(&l, b, 10, "再尾插 6..10");

    check(list_get(&l, 0, &(int){0}) == 0, "get(0) 应该成功");
    int out = 0;
    check(list_get(&l, 0, &out) == 0 && out == 5, "get(0) 是 5");
    check(list_get(&l, 9, &out) == 0 && out == 10, "get(9) 是 10");
    check(list_get(&l, 10, &out) == -1, "get(len) 应该失败");
    check(list_find(&l, 5) == 0, "find(5) 是 0");
    check(list_find(&l, 1) == 4, "find(1) 是 4");
    check(list_find(&l, 99) == l.len, "找不到返回 len");

    list_free(&l);
}

static void test_insert_remove(void)
{
    puts("insert / remove");
    IntList l;
    list_init(&l);

    check(list_insert(&l, 0, 7) == 0, "空表 insert(0)");
    int a[] = { 7 };
    check_list(&l, a, 1, "空表插入后");

    check(list_insert(&l, 1, 9) == 0, "insert(len) 尾插");
    int b[] = { 7, 9 };
    check_list(&l, b, 2, "尾插后");

    check(list_insert(&l, 0, 5) == 0, "头插");
    int c[] = { 5, 7, 9 };
    check_list(&l, c, 3, "头插后");

    check(list_insert(&l, 2, 8) == 0, "中间插入");
    int d[] = { 5, 7, 8, 9 };
    check_list(&l, d, 4, "中间插入后");

    check(list_insert(&l, 5, 100) == -1, "insert(len+1) 应该失败");
    check_list(&l, d, 4, "失败插入后不变");

    check(list_remove(&l, 0) == 0, "删除头");
    int e[] = { 7, 8, 9 };
    check_list(&l, e, 3, "删除头后");

    check(list_remove(&l, 1) == 0, "删除中间");
    int f[] = { 7, 9 };
    check_list(&l, f, 2, "删除中间后");

    check(list_remove(&l, 1) == 0, "删除尾");
    int g[] = { 7 };
    check_list(&l, g, 1, "删除尾后");

    check(list_remove(&l, 1) == -1, "remove(len) 应该失败");
    check_list(&l, g, 1, "失败删除后不变");

    check(list_remove(&l, 0) == 0, "删空");
    check_list(&l, NULL, 0, "删空后");

    list_free(&l);
}

static void test_reverse(void)
{
    puts("reverse");
    IntList l;
    list_init(&l);

    check(list_reverse(&l) == 0, "空表反转");
    check_list(&l, NULL, 0, "空表反转后");

    list_push_back(&l, 1);
    check(list_reverse(&l) == 0, "单节点反转");
    int one[] = { 1 };
    check_list(&l, one, 1, "单节点反转后");

    for (int i = 2; i <= 6; i++) {
        list_push_back(&l, i);
    }
    check(list_reverse(&l) == 0, "多节点反转");
    int rev[] = { 6, 5, 4, 3, 2, 1 };
    check_list(&l, rev, 6, "多节点反转后");

    check(list_reverse(&l) == 0, "再反转一次");
    int back[] = { 1, 2, 3, 4, 5, 6 };
    check_list(&l, back, 6, "两次反转恢复原序");

    list_free(&l);
}

static void test_remove_value(void)
{
    puts("remove_value（指针的指针）");
    IntList l;
    list_init(&l);
    for (int i = 1; i <= 5; i++) {
        list_push_back(&l, i);
    }

    check(list_remove_value(&l, 1) == 1, "删除头 1");
    int a[] = { 2, 3, 4, 5 };
    check_list(&l, a, 4, "删除头后");

    check(list_remove_value(&l, 3) == 1, "删除中间 3");
    int b[] = { 2, 4, 5 };
    check_list(&l, b, 3, "删除中间后");

    check(list_remove_value(&l, 5) == 1, "删除尾 5");
    int c[] = { 2, 4 };
    check_list(&l, c, 2, "删除尾后");

    check(list_remove_value(&l, 99) == 0, "删除不存在的值返回 0");
    check_list(&l, c, 2, "删除不存在后不变");

    list_push_back(&l, 2);
    int d[] = { 2, 4, 2 };
    check_list(&l, d, 3, "加入重复值");
    check(list_remove_value(&l, 2) == 1, "重复值删除一个");
    int e[] = { 4, 2 };
    check_list(&l, e, 2, "删除的是第一个 2");

    list_free(&l);
}

static void test_many(void)
{
    puts("大量节点");
    IntList l;
    list_init(&l);
    for (int i = 0; i < 2000; i++) {
        check(list_push_back(&l, i) == 0, "批量尾插");
    }
    check(l.len == 2000, "2000 个节点 len 正确");
    check(count_nodes(&l) == 2000, "真实节点数 2000");
    check(list_get(&l, 1999, &(int){0}) == 0, "取最后一个");
    int out = 0;
    check(list_get(&l, 1999, &out) == 0 && out == 1999, "最后一个是 1999");

    check(list_reverse(&l) == 0, "大量节点反转");
    check(list_get(&l, 0, &out) == 0 && out == 1999, "反转后第一个是 1999");
    check(list_get(&l, 1999, &out) == 0 && out == 0, "反转后最后是 0");
    check(count_nodes(&l) == 2000, "反转后节点数不变");

    list_free(&l);
}

static void test_random_against_model(void)
{
    puts("随机操作 vs 数组模型");
    enum { MODEL_MAX = 512, STEPS = 10000 };
    int model[MODEL_MAX];
    size_t mlen = 0;
    IntList l;
    list_init(&l);

    uint32_t seed = 0x9e3779b9u;
    for (int step = 0; step < STEPS; step++) {
        seed = seed * 1664525u + 1013904223u;
        unsigned op = (seed >> 16) % 5u;
        int val = (int)(seed % 2001u) - 1000;

        if (op == 0 && mlen < MODEL_MAX) {
            if (list_push_front(&l, val) != 0) {
                g_fail++;
                printf("  [失败] 第 %d 步 push_front\n", step);
                break;
            }
            memmove(model + 1, model, mlen * sizeof *model);
            model[0] = val;
            mlen++;
        } else if (op == 1 && mlen < MODEL_MAX) {
            if (list_push_back(&l, val) != 0) {
                g_fail++;
                printf("  [失败] 第 %d 步 push_back\n", step);
                break;
            }
            model[mlen++] = val;
        } else if (op == 2 && mlen < MODEL_MAX) {
            size_t idx = (seed >> 8) % (mlen + 1);
            if (list_insert(&l, idx, val) != 0) {
                g_fail++;
                printf("  [失败] 第 %d 步 insert(%zu)\n", step, idx);
                break;
            }
            memmove(model + idx + 1, model + idx,
                    (mlen - idx) * sizeof *model);
            model[idx] = val;
            mlen++;
        } else if (op == 3 && mlen > 0) {
            size_t idx = (seed >> 8) % mlen;
            if (list_remove(&l, idx) != 0) {
                g_fail++;
                printf("  [失败] 第 %d 步 remove(%zu)\n", step, idx);
                break;
            }
            memmove(model + idx, model + idx + 1,
                    (mlen - idx - 1) * sizeof *model);
            mlen--;
        } else if (op == 4 && mlen > 0) {
            int target = model[(seed >> 8) % mlen];
            if (list_remove_value(&l, target) != 1) {
                g_fail++;
                printf("  [失败] 第 %d 步 remove_value(%d)\n", step, target);
                break;
            }
            size_t idx = 0;
            while (idx < mlen && model[idx] != target) {
                idx++;
            }
            memmove(model + idx, model + idx + 1,
                    (mlen - idx - 1) * sizeof *model);
            mlen--;
        }

        if (l.len != mlen) {
            g_fail++;
            printf("  [失败] 第 %d 步 len 不一致：模型 %zu，实现 %zu\n",
                   step, mlen, l.len);
            break;
        }
        if (count_nodes(&l) != mlen) {
            g_fail++;
            printf("  [失败] 第 %d 步节点数不一致\n", step);
            break;
        }
        const Node *p = l.head.next;
        int bad = 0;
        for (size_t i = 0; i < mlen; i++, p = p->next) {
            if (!p || p->value != model[i]) {
                bad = 1;
                break;
            }
        }
        if (bad) {
            g_fail++;
            printf("  [失败] 第 %d 步内容不一致\n", step);
            break;
        }
    }
    check(l.len == mlen, "随机操作结束后 len 一致");
    check(count_nodes(&l) == mlen, "随机操作结束后节点数一致");

    list_free(&l);
    check(l.len == 0 && l.head.next == NULL, "随机测试后 free 归零");
}

int main(void)
{
    puts("========== 链表测试台 ==========");
    test_empty();
    test_push();
    test_insert_remove();
    test_reverse();
    test_remove_value();
    test_many();
    test_random_against_model();

    printf("\n__RESULT__ pass=%d fail=%d\n", g_pass, g_fail);
    return g_fail ? 1 : 0;
}
