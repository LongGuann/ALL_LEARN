/* ============================================================
 * 06 · 哈希表测试台
 *
 * 覆盖 put/get/remove、冲突链、扩容、key 复制、随机对照。
 * 运行：
 *   gcc -std=c11 -O2 -Wall -Wextra -Wpedantic -o /tmp/t06 tests/test_06_hashmap.c
 *   /tmp/t06
 * 含 ASan：
 *   bash tests/run_tests.sh 06
 * ============================================================ */
#define DS_NO_MAIN
#include "../examples/06_hashmap.c"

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

/* 数所有桶里的节点总数，应该等于 m->size。 */
static size_t count_entries(const HashMap *m)
{
    size_t n = 0;
    for (size_t i = 0; i < m->nbuckets; i++) {
        for (const HashNode *p = m->buckets[i]; p; p = p->next) {
            n++;
        }
    }
    return n;
}

static int buckets_power_of_two(const HashMap *m)
{
    return m->nbuckets > 0 && (m->nbuckets & (m->nbuckets - 1)) == 0;
}

static void test_empty(void)
{
    puts("空表 / 参数检查");
    HashMap m;
    check(map_init(&m) == 0, "init 成功");
    check(m.buckets != NULL, "buckets 已分配");
    check(m.nbuckets == INIT_BUCKETS, "初始桶数 8");
    check(m.size == 0, "size=0");
    check(buckets_power_of_two(&m), "桶数是 2 的幂");

    int v = 12345;
    check(map_get(&m, "nope", &v) == 0, "空表 get 返回 0");
    check(v == 12345, "get 失败不改 out");
    check(map_remove(&m, "nope") == 0, "空表 remove 返回 0");
    check(map_size(&m) == 0, "size 仍是 0");

    check(map_put(&m, NULL, 1) == -1, "put(NULL) 失败");
    check(map_get(&m, NULL, &v) == 0, "get(NULL) 返回 0");
    check(map_remove(&m, NULL) == 0, "remove(NULL) 返回 0");
    check(map_get(&m, "x", NULL) == 0, "get(out=NULL) 返回 0");

    map_free(&m);
    check(m.buckets == NULL && m.nbuckets == 0 && m.size == 0,
          "free 之后归零");
}

static void test_basic(void)
{
    puts("put / get / 更新 / 删除");
    HashMap m;
    map_init(&m);

    const char *keys[] = { "alice", "bob", "carol", "dave", "eve" };
    for (int i = 0; i < 5; i++) {
        check(map_put(&m, keys[i], i * 10) == 0, "put 成功");
    }
    check(map_size(&m) == 5, "size=5");
    check(count_entries(&m) == 5, "链上节点总数=5");

    int v = -1;
    for (int i = 0; i < 5; i++) {
        check(map_get(&m, keys[i], &v) == 1, "get 命中");
        check(v == i * 10, "get 值正确");
    }
    v = -1;
    check(map_get(&m, "zed", &v) == 0, "不存在的键返回 0");
    check(v == -1, "get 失败不改 out");

    /* 更新 */
    check(map_put(&m, "alice", 999) == 0, "更新已存在的键");
    check(map_get(&m, "alice", &v) == 1 && v == 999, "值已更新");
    check(map_size(&m) == 5, "更新不增加 size");
    check(count_entries(&m) == 5, "更新不增加节点");

    /* 删除 */
    check(map_remove(&m, "bob") == 1, "删除 bob");
    check(map_get(&m, "bob", &v) == 0, "bob 已不存在");
    check(map_size(&m) == 4, "size=4");
    check(map_remove(&m, "bob") == 0, "重复删除返回 0");
    check(map_size(&m) == 4, "重复删除不改 size");
    check(count_entries(&m) == 4, "节点数=4");

    /* 删除后重新插入 */
    check(map_put(&m, "bob", 55) == 0, "重新插入 bob");
    check(map_get(&m, "bob", &v) == 1 && v == 55, "重新插入的值正确");
    check(map_size(&m) == 5, "size 回到 5");

    map_free(&m);
}

static void test_empty_and_long_key(void)
{
    puts("空字符串 / 超长 key / key 复制");
    HashMap m;
    map_init(&m);

    check(map_put(&m, "", 7) == 0, "空字符串 key 可以插入");
    int v = 0;
    check(map_get(&m, "", &v) == 1 && v == 7, "空字符串 key 可以查找");
    check(map_remove(&m, "") == 1, "空字符串 key 可以删除");

    char longkey[2048];
    memset(longkey, 'x', sizeof longkey - 1);
    longkey[sizeof longkey - 1] = '\0';
    check(map_put(&m, longkey, 88) == 0, "2047 字节的 key 可以插入");
    check(map_get(&m, longkey, &v) == 1 && v == 88, "超长 key 可以查找");
    check(map_remove(&m, longkey) == 1, "超长 key 可以删除");

    /* key 必须是复制的，不能借用调用者的缓冲区 */
    char buf[32];
    strcpy(buf, "temp-key");
    check(map_put(&m, buf, 12345) == 0, "插入 temp-key");
    strcpy(buf, "changed");
    check(map_get(&m, "temp-key", &v) == 1 && v == 12345,
          "修改原缓冲区后，表里的 key 不受影响");
    check(map_get(&m, "changed", &v) == 0, "changed 不是表里的 key");
    check(map_remove(&m, "temp-key") == 1, "删除 temp-key");

    map_free(&m);
}

static void test_many_and_resize(void)
{
    puts("大量 key / 扩容 / 装载因子");
    enum { N = 5000 };
    HashMap m;
    map_init(&m);

    char key[32];
    for (int i = 0; i < N; i++) {
        snprintf(key, sizeof key, "key-%d", i);
        if (map_put(&m, key, i) != 0) {
            g_fail++;
            printf("  [失败] 第 %d 个 put 失败\n", i);
            break;
        }
    }
    check(map_size(&m) == N, "size=5000");
    check(count_entries(&m) == N, "节点数=5000");
    check(m.nbuckets > INIT_BUCKETS, "发生了扩容");
    check(buckets_power_of_two(&m), "扩容后桶数仍是 2 的幂");
    check(m.size * 4 <= m.nbuckets * 3, "装载因子不超过 0.75");

    int v = 0;
    int all_ok = 1;
    for (int i = 0; i < N; i++) {
        snprintf(key, sizeof key, "key-%d", i);
        if (map_get(&m, key, &v) != 1 || v != i) {
            all_ok = 0;
            printf("  [失败] key-%d 查找失败\n", i);
            break;
        }
    }
    check(all_ok, "5000 个 key 全部能查到");

    for (int i = 0; i < N; i += 2) {
        snprintf(key, sizeof key, "key-%d", i);
        if (map_remove(&m, key) != 1) {
            all_ok = 0;
            printf("  [失败] key-%d 删除失败\n", i);
            break;
        }
        if (map_get(&m, key, &v) != 0) {
            all_ok = 0;
            printf("  [失败] key-%d 删除后还能查到\n", i);
            break;
        }
    }
    check(all_ok, "删除一半后行为正确");
    check(map_size(&m) == N / 2, "size=2500");
    check(count_entries(&m) == N / 2, "节点数=2500");

    for (int i = 0; i < N; i += 2) {
        snprintf(key, sizeof key, "key-%d", i);
        if (map_get(&m, key, &v) != 0) {
            all_ok = 0;
            break;
        }
    }
    check(all_ok, "删掉的 key 全部查不到");

    map_free(&m);
}

static void test_random_against_model(void)
{
    puts("随机操作 vs 模型");
    enum { POOL = 100, STEPS = 20000 };
    int value[POOL];
    int used[POOL];
    memset(used, 0, sizeof used);

    HashMap m;
    map_init(&m);

    uint32_t seed = 0x31415926u;
    for (int step = 0; step < STEPS; step++) {
        seed = seed * 1664525u + 1013904223u;
        unsigned op = (seed >> 16) % 3u;
        int idx = (int)((seed >> 8) % POOL);
        char key[16];
        snprintf(key, sizeof key, "k%d", idx);

        if (op == 0) {
            int val = (int)(seed % 10000u);
            if (map_put(&m, key, val) != 0) {
                g_fail++;
                printf("  [失败] 第 %d 步 put\n", step);
                break;
            }
            value[idx] = val;
            used[idx] = 1;
        } else if (op == 1) {
            int out = -999;
            int got = map_get(&m, key, &out);
            if (used[idx]) {
                if (got != 1 || out != value[idx]) {
                    g_fail++;
                    printf("  [失败] 第 %d 步 get 值不对\n", step);
                    break;
                }
            } else if (got != 0 || out != -999) {
                g_fail++;
                printf("  [失败] 第 %d 步 get 不存在的 key\n", step);
                break;
            }
        } else {
            int got = map_remove(&m, key);
            if (used[idx]) {
                if (got != 1) {
                    g_fail++;
                    printf("  [失败] 第 %d 步 remove 已存在\n", step);
                    break;
                }
                used[idx] = 0;
            } else if (got != 0) {
                g_fail++;
                printf("  [失败] 第 %d 步 remove 不存在\n", step);
                break;
            }
        }

        if (step % 100 == 0) {
            size_t want_size = 0;
            for (int i = 0; i < POOL; i++) {
                want_size += (size_t)used[i];
            }
            if (map_size(&m) != want_size || count_entries(&m) != want_size) {
                g_fail++;
                printf("  [失败] 第 %d 步 size/节点数不一致\n", step);
                break;
            }
        }
    }

    size_t want_size = 0;
    for (int i = 0; i < POOL; i++) {
        want_size += (size_t)used[i];
    }
    check(map_size(&m) == want_size, "随机操作后 size 一致");
    check(count_entries(&m) == want_size, "随机操作后节点数一致");

    int all_ok = 1;
    for (int i = 0; i < POOL; i++) {
        char key[16];
        snprintf(key, sizeof key, "k%d", i);
        int out = 0;
        int got = map_get(&m, key, &out);
        if (used[i] != (got == 1) || (used[i] && out != value[i])) {
            all_ok = 0;
            break;
        }
    }
    check(all_ok, "随机操作后每个 key 与模型一致");

    map_free(&m);
}

int main(void)
{
    puts("========== 哈希表测试台 ==========");
    test_empty();
    test_basic();
    test_empty_and_long_key();
    test_many_and_resize();
    test_random_against_model();

    printf("\n__RESULT__ pass=%d fail=%d\n", g_pass, g_fail);
    return g_fail ? 1 : 0;
}
