/* ============================================================
 * 06 · 哈希表示例（链地址法 + 自动扩容）
 *
 * 编译运行：
 *   gcc -std=c11 -O2 -Wall -Wextra -Wpedantic -o 06_hashmap 06_hashmap.c
 *   ./06_hashmap
 *
 * 结构：
 *   一个桶数组（HashNode **buckets）
 *   每个桶挂一条链表，存哈希到同一个下标的键值对
 *
 * 看完这个示例，你应该能回答：
 *   - 哈希函数把字符串变成什么？为什么用 unsigned char？
 *   - 冲突了怎么办？为什么还能正确查找？
 *   - 装载因子是什么？为什么满了要扩容？
 *   - 扩容时为什么不需要重新 malloc 每个节点？
 *   - key 是复制还是借用？谁负责 free？
 * ============================================================ */
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define INIT_BUCKETS 8

typedef struct HashNode {
    char *key;
    int value;
    struct HashNode *next;
} HashNode;

typedef struct {
    HashNode **buckets;
    size_t nbuckets;       /* 桶的数量，始终是 2 的幂 */
    size_t size;           /* 键值对数量 */
} HashMap;

/* ------------------------------------------------------------
 * FNV-1a 哈希：逐字节异或再乘质数。
 *
 * 用 unsigned char：char 在有些平台是有符号的，负值扩展会
 * 影响哈希结果。哈希函数必须按"无符号字节"处理。
 * ------------------------------------------------------------ */
static uint32_t fnv1a(const char *key)
{
    const unsigned char *p = (const unsigned char *)key;
    uint32_t h = 2166136261u;          /* FNV offset basis */
    while (*p) {
        h ^= *p++;
        h *= 16777619u;                /* FNV prime */
    }
    return h;
}

static size_t bucket_index(const HashMap *m, const char *key)
{
    return (size_t)(fnv1a(key) & (uint32_t)(m->nbuckets - 1));
}

int map_init(HashMap *m)
{
    m->buckets = calloc(INIT_BUCKETS, sizeof *m->buckets);
    if (!m->buckets) {
        m->nbuckets = 0;
        m->size = 0;
        return -1;
    }
    m->nbuckets = INIT_BUCKETS;
    m->size = 0;
    return 0;
}

/* ------------------------------------------------------------
 * 扩容 + 重新哈希。
 *
 * 桶数翻倍（保持 2 的幂），把旧桶里的节点按新下标重新挂好。
 * 节点本身不重新分配，只改 next 指针 —— 所以不会失败。
 * 新桶数组分配失败时返回 -1，旧表完全不动。
 * ------------------------------------------------------------ */
static int map_resize(HashMap *m, size_t new_n)
{
    if (new_n < INIT_BUCKETS || (new_n & (new_n - 1)) != 0) {
        return -1;                     /* 必须是 2 的幂 */
    }
    if (new_n > SIZE_MAX / sizeof *m->buckets) {
        return -1;
    }
    HashNode **nb = calloc(new_n, sizeof *nb);
    if (!nb) {
        return -1;
    }

    for (size_t i = 0; i < m->nbuckets; i++) {
        HashNode *p = m->buckets[i];
        while (p) {
            HashNode *next = p->next;
            size_t idx = (size_t)(fnv1a(p->key) & (uint32_t)(new_n - 1));
            p->next = nb[idx];
            nb[idx] = p;
            p = next;
        }
    }

    free(m->buckets);
    m->buckets = nb;
    m->nbuckets = new_n;
    return 0;
}

/* ------------------------------------------------------------
 * put：
 *   1. 找到桶，先看 key 是否已存在；存在就更新 value；
 *   2. 不存在：必要时扩容（失败也不影响插入，只是桶更挤）；
 *   3. 复制 key，分配节点，头插到桶里。
 *
 * 失败时表保持原状（key 和节点都分配成功后才挂链）。
 * ------------------------------------------------------------ */
int map_put(HashMap *m, const char *key, int value)
{
    if (!m || !key) {
        return -1;
    }

    size_t idx = bucket_index(m, key);
    for (HashNode *p = m->buckets[idx]; p; p = p->next) {
        if (strcmp(p->key, key) == 0) {
            p->value = value;          /* 已存在：只更新，不新增 */
            return 0;
        }
    }

    /* 装载因子超过 0.75 就扩容；失败也继续插入 */
    if (m->size >= m->nbuckets - m->nbuckets / 4) {
        if (m->nbuckets <= SIZE_MAX / 2) {
            if (map_resize(m, m->nbuckets * 2) == 0) {
                idx = bucket_index(m, key);   /* 桶变了，下标要重算 */
            }
        }
    }

    size_t klen = strlen(key) + 1;
    if (klen == 0 || klen > SIZE_MAX / sizeof(char)) {
        return -1;
    }
    char *copy = malloc(klen);
    if (!copy) {
        return -1;
    }
    HashNode *n = malloc(sizeof *n);
    if (!n) {
        free(copy);                    /* 节点失败，key 也要收回 */
        return -1;
    }
    memcpy(copy, key, klen);
    n->key = copy;
    n->value = value;
    n->next = m->buckets[idx];
    m->buckets[idx] = n;
    m->size++;
    return 0;
}

/* 找到返回 1，并把值写进 *out；找不到返回 0。 */
int map_get(const HashMap *m, const char *key, int *out)
{
    if (!m || !key || !out) {
        return 0;
    }
    size_t idx = bucket_index(m, key);
    for (const HashNode *p = m->buckets[idx]; p; p = p->next) {
        if (strcmp(p->key, key) == 0) {
            *out = p->value;
            return 1;
        }
    }
    return 0;
}

/* 删除：用指针的指针摘链，和第 02 篇链表的做法一样。 */
int map_remove(HashMap *m, const char *key)
{
    if (!m || !key) {
        return 0;
    }
    size_t idx = bucket_index(m, key);
    HashNode **pp = &m->buckets[idx];
    while (*pp) {
        HashNode *cur = *pp;
        if (strcmp(cur->key, key) == 0) {
            *pp = cur->next;
            free(cur->key);            /* key 是 put 时复制的 */
            free(cur);
            m->size--;
            return 1;
        }
        pp = &cur->next;
    }
    return 0;
}

size_t map_size(const HashMap *m)
{
    return m ? m->size : 0;
}

void map_free(HashMap *m)
{
    if (!m) {
        return;
    }
    for (size_t i = 0; i < m->nbuckets; i++) {
        HashNode *p = m->buckets[i];
        while (p) {
            HashNode *next = p->next;
            free(p->key);
            free(p);
            p = next;
        }
    }
    free(m->buckets);
    m->buckets = NULL;
    m->nbuckets = 0;
    m->size = 0;
}

/* ------------------------------------------------------------
 * 打印辅助
 * ------------------------------------------------------------ */
void map_print_buckets(const HashMap *m)
{
    printf("nbuckets=%zu size=%zu load=%.2f\n",
           m->nbuckets, m->size,
           m->nbuckets ? (double)m->size / (double)m->nbuckets : 0.0);
    for (size_t i = 0; i < m->nbuckets; i++) {
        printf("  [%2zu]", i);
        for (const HashNode *p = m->buckets[i]; p; p = p->next) {
            printf(" -> %s=%d", p->key, p->value);
        }
        putchar('\n');
    }
}

#ifndef DS_NO_MAIN
int main(void)
{
    HashMap m;
    if (map_init(&m) != 0) {
        puts("初始化失败");
        return 1;
    }

    puts("========== 1. 插入与桶分布 ==========");
    const char *names[] = {
        "alice", "bob", "carol", "dave", "eve", "frank", "grace",
        "heidi", "ivan", "judy", "mallory", "niaj", "olivia", "peggy"
    };
    for (size_t i = 0; i < sizeof names / sizeof names[0]; i++) {
        map_put(&m, names[i], (int)i + 1);
    }
    map_print_buckets(&m);
    puts("\n同一个桶里的多个 key 就是冲突；它们用链表串起来。");
    puts("查找时先算桶下标，再在链上逐个 strcmp —— 所以冲突不影响正确性。");

    puts("\n========== 2. 查找与更新 ==========");
    int v = 0;
    int rc = map_get(&m, "alice", &v);
    printf("get(alice) = %d, value=%d\n", rc, v);
    rc = map_get(&m, "peggy", &v);
    printf("get(peggy) = %d, value=%d\n", rc, v);
    printf("get(zed)   = %d（0 表示没找到）\n", map_get(&m, "zed", &v));

    size_t before = map_size(&m);
    map_put(&m, "alice", 999);         /* 已存在：更新 */
    map_get(&m, "alice", &v);
    printf("更新 alice 后：size %zu -> %zu，value=%d\n",
           before, map_size(&m), v);

    puts("\n========== 3. 删除 ==========");
    printf("remove(bob) = %d\n", map_remove(&m, "bob"));
    printf("remove(bob) = %d（第二次没找到）\n", map_remove(&m, "bob"));
    printf("get(bob)    = %d（0 表示没找到）\n", map_get(&m, "bob", &v));
    printf("size = %zu\n", map_size(&m));

    puts("\n========== 4. 扩容：装载因子超过 0.75 ==========");
    HashMap big;
    map_init(&big);
    size_t last_buckets = big.nbuckets;
    char key[32];
    for (int i = 0; i < 200; i++) {
        snprintf(key, sizeof key, "key-%d", i);
        if (map_put(&big, key, i) != 0) {
            printf("put 失败：%s\n", key);
            break;
        }
        if (big.nbuckets != last_buckets) {
            printf("插入到 %3d 个键时扩容：nbuckets %zu -> %zu\n",
                   i + 1, last_buckets, big.nbuckets);
            last_buckets = big.nbuckets;
        }
    }
    printf("最终：size=%zu nbuckets=%zu load=%.3f\n",
           map_size(&big), big.nbuckets,
           (double)map_size(&big) / (double)big.nbuckets);

    /* 统计桶的分布 */
    size_t empty = 0, max_chain = 0;
    for (size_t i = 0; i < big.nbuckets; i++) {
        size_t len = 0;
        for (const HashNode *p = big.buckets[i]; p; p = p->next) {
            len++;
        }
        if (len == 0) {
            empty++;
        }
        if (len > max_chain) {
            max_chain = len;
        }
    }
    printf("桶分布：空桶 %zu 个，最长链 %zu 个节点\n", empty, max_chain);
    puts("装得太满，链会变长，查找退化成 O(链长)；扩容把链摊薄。");

    puts("\n========== 5. key 的所有权：put 会复制 ==========");
    char buf[32];
    strcpy(buf, "temp-key");
    map_put(&big, buf, 12345);
    strcpy(buf, "changed");            /* 改掉原来的缓冲区 */
    printf("修改原缓冲区后，get(temp-key) = %d",
           map_get(&big, "temp-key", &v));
    printf("，value=%d\n", v);
    puts("说明表里存的是副本，不是指向 buf 的指针。");
    puts("remove/free 时由表负责释放这份副本。");

    map_free(&big);
    map_free(&m);
    printf("\nfree 之后：m.size=%zu m.nbuckets=%zu m.buckets=%p\n",
           m.size, m.nbuckets, (void *)m.buckets);
    return 0;
}
#endif /* DS_NO_MAIN */
