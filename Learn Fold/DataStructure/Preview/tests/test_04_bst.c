/* ============================================================
 * 04 · 二叉搜索树测试台
 *
 * 覆盖插入/查找/删除三种情况/四种遍历/高度/退化树/随机对照。
 * 运行：
 *   gcc -std=c11 -O2 -Wall -Wextra -Wpedantic -o /tmp/t04 tests/test_04_bst.c
 *   /tmp/t04
 * 含 ASan：
 *   bash tests/run_tests.sh 04
 * ============================================================ */
#define DS_NO_MAIN
#include "../examples/04_bst.c"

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

static void check_array(const int *got, size_t n, const int *want, size_t wn,
                        const char *what)
{
    if (n != wn) {
        g_fail++;
        printf("  [失败] %s（长度期望 %zu，实际 %zu）\n", what, wn, n);
        return;
    }
    for (size_t i = 0; i < n; i++) {
        if (got[i] != want[i]) {
            g_fail++;
            printf("  [失败] %s：下标 %zu 期望 %d，实际 %d\n",
                   what, i, want[i], got[i]);
            return;
        }
    }
    g_pass++;
}

static void test_empty(void)
{
    puts("空树");
    BST t;
    bst_init(&t);
    check(t.root == NULL, "init 之后 root 是 NULL");
    check(bst_size(&t) == 0, "size = 0");
    check(bst_height(&t) == 0, "空树高度 = 0");
    check(bst_contains(&t, 1) == 0, "空树 contains 返回 0");
    check(bst_remove(&t, 1) == 1, "空树 remove 返回 1（没找到）");

    int buf[4];
    check(bst_inorder(&t, buf, 4) == 0, "空树中序写入 0 个");
    check(bst_preorder(&t, buf, 4) == 0, "空树前序写入 0 个");
    check(bst_postorder(&t, buf, 4) == 0, "空树后序写入 0 个");
    check(bst_levelorder(&t, buf, 4) == 0, "空树层序写入 0 个");

    bst_free(&t);
    check(t.root == NULL && t.size == 0, "free 后归零");
}

static void test_insert_search(void)
{
    puts("插入 / 重复 / 查找");
    BST t;
    bst_init(&t);

    int keys[] = { 50, 30, 70, 20, 40, 60, 80, 35, 45, 65 };
    for (size_t i = 0; i < sizeof keys / sizeof keys[0]; i++) {
        check(bst_insert(&t, keys[i]) == 0, "首次插入应该返回 0");
        check(bst_size(&t) == i + 1, "size 每次加 1");
    }
    check(bst_insert(&t, 50) == 1, "重复键返回 1");
    check(bst_insert(&t, 35) == 1, "重复键 35 返回 1");
    check(bst_size(&t) == 10, "重复插入不改变 size");

    int yes[] = { 50, 30, 20, 80, 35, 65 };
    for (size_t i = 0; i < sizeof yes / sizeof yes[0]; i++) {
        check(bst_contains(&t, yes[i]) == 1, "存在的键应该找到");
    }
    int no[] = { 0, 10, 55, 99, -100, 81 };
    for (size_t i = 0; i < sizeof no / sizeof no[0]; i++) {
        check(bst_contains(&t, no[i]) == 0, "不存在的键应该找不到");
    }

    check(bst_height(&t) == 4, "这棵树的 height 是 4");

    BST one;
    bst_init(&one);
    bst_insert(&one, 42);
    check(bst_height(&one) == 1, "单节点高度 = 1");
    check(bst_contains(&one, 42) == 1, "单节点能找到");
    bst_free(&one);

    bst_free(&t);
}

static void test_traversals(void)
{
    puts("四种遍历");
    BST t;
    bst_init(&t);
    int keys[] = { 50, 30, 70, 20, 40, 60, 80, 35, 45, 65 };
    for (size_t i = 0; i < sizeof keys / sizeof keys[0]; i++) {
        bst_insert(&t, keys[i]);
    }

    int buf[32];
    size_t n;

    n = bst_inorder(&t, buf, 32);
    int in[] = { 20, 30, 35, 40, 45, 50, 60, 65, 70, 80 };
    check_array(buf, n, in, 10, "中序");

    n = bst_preorder(&t, buf, 32);
    int pre[] = { 50, 30, 20, 40, 35, 45, 70, 60, 65, 80 };
    check_array(buf, n, pre, 10, "前序");

    n = bst_postorder(&t, buf, 32);
    int post[] = { 20, 35, 45, 40, 30, 65, 60, 80, 70, 50 };
    check_array(buf, n, post, 10, "后序");

    n = bst_levelorder(&t, buf, 32);
    int level[] = { 50, 30, 70, 20, 40, 60, 80, 35, 45, 65 };
    check_array(buf, n, level, 10, "层序");

    /* cap 截断：只写前 3 个 */
    n = bst_inorder(&t, buf, 3);
    int cut[] = { 20, 30, 35 };
    check_array(buf, n, cut, 3, "中序 cap=3 截断");

    check(bst_inorder(&t, NULL, 10) == 0, "out=NULL 返回 0");
    check(bst_levelorder(&t, NULL, 10) == 0, "层序 out=NULL 返回 0");
    check(bst_levelorder(&t, buf, 0) == 0, "层序 cap=0 返回 0");

    bst_free(&t);
}

static void test_remove(void)
{
    puts("删除：叶子 / 单孩子 / 双孩子 / 根");
    BST t;
    bst_init(&t);
    int keys[] = { 50, 30, 70, 20, 40, 60, 80, 35, 45, 65 };
    for (size_t i = 0; i < sizeof keys / sizeof keys[0]; i++) {
        bst_insert(&t, keys[i]);
    }

    check(bst_remove(&t, 20) == 0, "删除叶子 20");
    check(bst_contains(&t, 20) == 0, "20 已经不在");
    check(bst_size(&t) == 9, "size 减 1");

    check(bst_remove(&t, 30) == 0, "删除单孩子 30");
    check(bst_contains(&t, 30) == 0, "30 已经不在");
    check(bst_contains(&t, 40) == 1 && bst_contains(&t, 35) == 1 &&
          bst_contains(&t, 45) == 1, "30 的孩子和孙子仍然在");
    check(bst_size(&t) == 8, "size 再减 1");

    check(bst_remove(&t, 50) == 0, "删除双孩子根 50");
    check(bst_contains(&t, 50) == 0, "50 已经不在");
    check(bst_size(&t) == 7, "size 再减 1");

    int buf[32];
    size_t n = bst_inorder(&t, buf, 32);
    int want[] = { 35, 40, 45, 60, 65, 70, 80 };
    check_array(buf, n, want, 7, "删除后中序仍然有序");

    check(bst_remove(&t, 999) == 1, "删除不存在的 999 返回 1");
    check(bst_size(&t) == 7, "失败的删除不改 size");

    /* 全部删空 */
    for (size_t i = 0; i < sizeof want / sizeof want[0]; i++) {
        check(bst_remove(&t, want[i]) == 0, "逐个删除");
    }
    check(bst_size(&t) == 0, "删空后 size=0");
    check(t.root == NULL, "删空后 root 是 NULL");
    check(bst_height(&t) == 0, "删空后 height=0");
    check(bst_inorder(&t, buf, 32) == 0, "删空后中序 0 个");

    bst_free(&t);
}

static void test_degenerate(void)
{
    puts("退化树");
    BST t;
    bst_init(&t);
    for (int i = 1; i <= 500; i++) {
        check(bst_insert(&t, i) == 0, "顺序插入");
    }
    check(bst_size(&t) == 500, "size=500");
    check(bst_height(&t) == 500, "顺序插入退化成高度 500");

    int buf[600];
    size_t n = bst_inorder(&t, buf, 600);
    check(n == 500, "退化树中序 500 个");
    check(buf[0] == 1 && buf[499] == 500, "退化树中序首尾正确");
    check(bst_contains(&t, 500) == 1, "能找到最后一个");

    bst_free(&t);
}

static void test_random_against_model(void)
{
    puts("随机操作 vs 有序数组模型");
    enum { MODEL_MAX = 256, STEPS = 10000 };
    int model[MODEL_MAX];
    size_t mlen = 0;
    BST t;
    bst_init(&t);

    uint32_t seed = 0x13579bdfu;
    for (int step = 0; step < STEPS; step++) {
        seed = seed * 1103515245u + 12345u;
        unsigned op = (seed >> 16) % 3u;
        int key = (int)(seed % 1000u) - 500;

        if (op == 0) {
            /* 插入 */
            size_t idx = 0;
            while (idx < mlen && model[idx] < key) {
                idx++;
            }
            int exists = (idx < mlen && model[idx] == key);
            if (!exists && mlen >= MODEL_MAX) {
                /* 模型满了就不再插新键，避免为了测试而无限增长 */
            } else {
                int rc = bst_insert(&t, key);
                if (exists) {
                    if (rc != 1) {
                        g_fail++;
                        printf("  [失败] 第 %d 步重复插入应返回 1\n", step);
                        break;
                    }
                } else {
                    if (rc != 0) {
                        g_fail++;
                        printf("  [失败] 第 %d 步插入应成功\n", step);
                        break;
                    }
                    memmove(model + idx + 1, model + idx,
                            (mlen - idx) * sizeof *model);
                    model[idx] = key;
                    mlen++;
                }
            }
        } else if (op == 1) {
            /* 删除 */
            size_t idx = 0;
            while (idx < mlen && model[idx] < key) {
                idx++;
            }
            int exists = (idx < mlen && model[idx] == key);
            int rc = bst_remove(&t, key);
            if (exists) {
                if (rc != 0) {
                    g_fail++;
                    printf("  [失败] 第 %d 步删除应成功\n", step);
                    break;
                }
                memmove(model + idx, model + idx + 1,
                        (mlen - idx - 1) * sizeof *model);
                mlen--;
            } else if (rc != 1) {
                g_fail++;
                printf("  [失败] 第 %d 步删除不存在应返回 1\n", step);
                break;
            }
        } else {
            /* 查找 */
            size_t idx = 0;
            while (idx < mlen && model[idx] < key) {
                idx++;
            }
            int exists = (idx < mlen && model[idx] == key);
            if (bst_contains(&t, key) != exists) {
                g_fail++;
                printf("  [失败] 第 %d 步 contains 不一致\n", step);
                break;
            }
        }

        if (bst_size(&t) != mlen) {
            g_fail++;
            printf("  [失败] 第 %d 步 size 不一致：模型 %zu，实现 %zu\n",
                   step, mlen, t.size);
            break;
        }
    }

    check(bst_size(&t) == mlen, "随机操作后 size 一致");
    int buf[MODEL_MAX];
    size_t n = bst_inorder(&t, buf, MODEL_MAX);
    check_array(buf, n, model, mlen, "随机操作后中序与模型一致");
    bst_free(&t);
}

int main(void)
{
    puts("========== 二叉搜索树测试台 ==========");
    test_empty();
    test_insert_search();
    test_traversals();
    test_remove();
    test_degenerate();
    test_random_against_model();

    printf("\n__RESULT__ pass=%d fail=%d\n", g_pass, g_fail);
    return g_fail ? 1 : 0;
}
