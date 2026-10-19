/* ============================================================
 * 01 · 顺序表（动态数组）示例
 *
 * 编译运行：
 *   gcc -std=c11 -O2 -Wall -Wextra -Wpedantic -o 01_vector 01_vector.c
 *   ./01_vector
 *
 * 看完这个示例，你应该能回答：
 *   - 为什么 push 的均摊复杂度是 O(1)？
 *   - 扩容时 realloc 可能做什么？旧指针为什么不能用？
 *   - 插入/删除为什么要 memmove，不能 memcpy？
 *   - 为什么说"指向顺序表内部的指针"很脆弱？
 * ============================================================ */
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define VEC_MIN_CAP 4

typedef struct {
    int *data;
    size_t len;
    size_t cap;
} IntVector;

/* ------------------------------------------------------------
 * 初始化：先不分配，第一次 push 时再要内存（lazy）。
 * 这样空表不占堆，init 也不会失败。
 * ------------------------------------------------------------ */
void vec_init(IntVector *v)
{
    v->data = NULL;
    v->len = 0;
    v->cap = 0;
}

void vec_free(IntVector *v)
{
    free(v->data);
    v->data = NULL;
    v->len = 0;
    v->cap = 0;
}

/* ------------------------------------------------------------
 * 扩容：把容量至少提到 need。
 *
 * 三个必须检查的地方：
 *   1. need 是否已经小于等于 cap（不用动）；
 *   2. need * sizeof(int) 是否溢出；
 *   3. realloc 失败时，旧指针不能被覆盖。
 * ------------------------------------------------------------ */
int vec_reserve(IntVector *v, size_t need)
{
    if (need <= v->cap) {
        return 0;
    }
    if (need > SIZE_MAX / sizeof *v->data) {
        return -1;
    }

    int *tmp = realloc(v->data, need * sizeof *tmp);
    if (!tmp) {
        return -1;                 /* v->data 仍然指向旧块，表可用 */
    }
    v->data = tmp;
    v->cap = need;
    return 0;
}

int vec_push(IntVector *v, int value)
{
    if (v->len == v->cap) {
        if (v->cap > SIZE_MAX / 2) {       /* 先检查，再翻倍 */
            return -1;
        }
        size_t new_cap = v->cap ? v->cap * 2 : VEC_MIN_CAP;
        if (vec_reserve(v, new_cap) != 0) {
            return -1;
        }
    }
    v->data[v->len++] = value;
    return 0;
}

/* ------------------------------------------------------------
 * 插入：idx 的合法范围是 [0, len]。
 * idx == len 等价于 push；idx == 0 是头插。
 *
 * 先把 [idx, len) 整体往后搬一格，再写新值。
 * 必须用 memmove：源和目标重叠，memcpy 的行为未定义。
 * ------------------------------------------------------------ */
int vec_insert(IntVector *v, size_t idx, int value)
{
    if (idx > v->len) {
        return -1;
    }
    if (v->len == v->cap) {
        if (v->cap > SIZE_MAX / 2) {
            return -1;
        }
        size_t new_cap = v->cap ? v->cap * 2 : VEC_MIN_CAP;
        if (vec_reserve(v, new_cap) != 0) {
            return -1;
        }
    }
    memmove(v->data + idx + 1, v->data + idx,
            (v->len - idx) * sizeof *v->data);
    v->data[idx] = value;
    v->len++;
    return 0;
}

/* 删除：idx 的合法范围是 [0, len)。后面的元素整体前移一格。 */
int vec_remove(IntVector *v, size_t idx)
{
    if (idx >= v->len) {
        return -1;
    }
    memmove(v->data + idx, v->data + idx + 1,
            (v->len - idx - 1) * sizeof *v->data);
    v->len--;
    return 0;
}

int vec_get(const IntVector *v, size_t idx, int *out)
{
    if (idx >= v->len) {
        return -1;
    }
    *out = v->data[idx];
    return 0;
}

size_t vec_find(const IntVector *v, int value)
{
    for (size_t i = 0; i < v->len; i++) {
        if (v->data[i] == value) {
            return i;
        }
    }
    return v->len;          /* 找不到：返回 len（一个不可能的下标） */
}

void vec_print(const char *tag, const IntVector *v)
{
    printf("%-18s len=%zu cap=%zu [", tag, v->len, v->cap);
    for (size_t i = 0; i < v->len; i++) {
        printf("%s%d", i ? ", " : "", v->data[i]);
    }
    puts("]");
}

/* ------------------------------------------------------------
 * 二分查找：只对有序表有效。
 * 注意 mid 的写法，以及返回值约定（找不到返回 len）。
 * ------------------------------------------------------------ */
size_t vec_bsearch(const IntVector *v, int target)
{
    size_t lo = 0, hi = v->len;          /* 左闭右开 [lo, hi) */
    while (lo < hi) {
        size_t mid = lo + (hi - lo) / 2;
        if (v->data[mid] == target) {
            return mid;
        } else if (v->data[mid] < target) {
            lo = mid + 1;
        } else {
            hi = mid;
        }
    }
    return v->len;
}

int cmp_int_asc(const void *a, const void *b)
{
    int x = *(const int *)a;
    int y = *(const int *)b;
    return (x > y) - (x < y);       /* 不要写 return x - y，会溢出 */
}

#ifndef DS_NO_MAIN
int main(void)
{
    puts("========== 1. 空表与懒分配 ==========");
    IntVector v;
    vec_init(&v);
    printf("init 之后：data=%p len=%zu cap=%zu\n",
           (void *)v.data, v.len, v.cap);

    puts("\n========== 2. push 与扩容轨迹 ==========");
    uintptr_t last_addr = 0;
    size_t last_cap = 0;
    for (int i = 1; i <= 17; i++) {
        if (vec_push(&v, i * 10) != 0) {
            puts("push 失败");
            vec_free(&v);
            return 1;
        }
        uintptr_t now = (uintptr_t)v.data;
        if (v.cap != last_cap) {
            printf("push %2d 后：len=%2zu cap=%2zu  data=%p%s\n",
                   i, v.len, v.cap, (void *)v.data,
                   last_addr && now != last_addr ? "  ← realloc 搬家了" : "");
            last_addr = now;
            last_cap = v.cap;
        }
    }
    vec_print("最终", &v);

    puts("\n观察：容量 4 → 8 → 16 → 32，每次翻倍。");
    puts("17 次 push 一共只发生了 4 次扩容、4 次搬移。");
    puts("把一次搬移的成本摊到 n 次 push 上，就是均摊 O(1)。");

    puts("\n========== 3. 指向内部的指针会失效 ==========");
    putchar('\n');

    /* 先在这块数据后面占一排小块，逼着下一次 realloc 搬家。
     * 真实程序里"后面刚好有别的数据"是常态，原地扩展只是运气。 */
    void *blockers[8];
    for (size_t i = 0; i < 8; i++) {
        blockers[i] = malloc(64);
    }

    uintptr_t addr_before = (uintptr_t)&v.data[0];   /* 只记地址值，不保留指针 */
    printf("记下第一个元素的地址：0x%lx，值是 %d\n",
           (unsigned long)addr_before, v.data[0]);
    size_t old_cap = v.cap;
    while (v.len < old_cap) {            /* 把容量填满 */
        vec_push(&v, 999);
    }
    printf("容量用满后：data=%p（记下的旧地址还是 0x%lx）\n",
           (void *)v.data, (unsigned long)addr_before);

    vec_push(&v, 1000);                  /* 触发扩容 */
    uintptr_t addr_after = (uintptr_t)v.data;
    printf("再次扩容后：data=%p\n", (void *)v.data);
    if (addr_after != addr_before) {
        puts("data 搬家了：刚才那个地址已经不属于这块表。");
        puts("如果之前存了 int *p = &v.data[0]，现在 p 就是悬空指针，不能再解引用。");
    } else {
        puts("这次 realloc 恰好原地扩展，但你不能依赖这一点：下次可能就搬家。");
    }
    printf("新旧地址相差 %lu 字节。\n",
           (unsigned long)(addr_after > addr_before
                               ? addr_after - addr_before
                               : addr_before - addr_after));
    puts("正确做法：保存下标，每次通过 v.data[i] 访问，或者重新取地址。");
    for (size_t i = 0; i < 8; i++) {
        free(blockers[i]);
    }

    puts("\n========== 4. 插入与删除 ==========");
    vec_free(&v);               /* 重新初始化前先释放，否则旧 data 泄漏 */
    vec_init(&v);
    for (int i = 1; i <= 5; i++) {
        vec_push(&v, i);
    }
    vec_print("初始", &v);
    vec_insert(&v, 0, 0);        vec_print("头部插入 0", &v);
    vec_insert(&v, 3, 99);       vec_print("下标 3 插入 99", &v);
    vec_insert(&v, v.len, 7);    vec_print("尾部插入 7", &v);
    vec_remove(&v, 0);           vec_print("删除下标 0", &v);
    vec_remove(&v, 2);           vec_print("删除下标 2", &v);
    vec_remove(&v, v.len - 1);   vec_print("删除最后一个", &v);

    puts("\n删除中间元素时，后面的所有元素都要往前搬 —— 这是 O(n)。");

    puts("\n========== 5. 查找 ==========");
    IntVector sorted;
    vec_init(&sorted);
    for (int i = 0; i < 20; i += 2) {
        vec_push(&sorted, i);        /* 0,2,4,...,18 */
    }
    vec_print("有序表", &sorted);

    printf("线性查找 12：下标 %zu\n", vec_find(&sorted, 12));
    printf("线性查找 13：下标 %zu（== len 表示没找到）\n",
           vec_find(&sorted, 13));
    printf("二分查找 12：下标 %zu\n", vec_bsearch(&sorted, 12));
    printf("二分查找 13：下标 %zu（== len 表示没找到）\n",
           vec_bsearch(&sorted, 13));

    puts("\n========== 6. qsort：让标准库帮你排序 ==========");
    IntVector rnd;
    vec_init(&rnd);
    int raw[] = { 42, -7, 0, 99, -100, 5, 5, 33 };
    for (size_t i = 0; i < sizeof raw / sizeof raw[0]; i++) {
        vec_push(&rnd, raw[i]);
    }
    vec_print("排序前", &rnd);
    qsort(rnd.data, rnd.len, sizeof *rnd.data, cmp_int_asc);
    vec_print("排序后", &rnd);
    printf("排序后二分查找 33：下标 %zu\n", vec_bsearch(&rnd, 33));

    puts("\n========== 7. reserve 与边界 ==========");
    IntVector r;
    vec_init(&r);
    printf("reserve(100) 返回 %d\n", vec_reserve(&r, 100));
    printf("cap=%zu len=%zu\n", r.cap, r.len);
    printf("reserve(10) 返回 %d（已经够了，不动）\n", vec_reserve(&r, 10));
    printf("cap 仍然是 %zu\n", r.cap);

    int out = -1;
    printf("空表 get(0) 返回 %d，out 保持 %d\n", vec_get(&r, 0, &out), out);
    printf("空表 remove(0) 返回 %d\n", vec_remove(&r, 0));

    vec_free(&r);
    printf("free 之后：data=%p len=%zu cap=%zu\n",
           (void *)r.data, r.len, r.cap);

    vec_free(&sorted);
    vec_free(&rnd);
    vec_free(&v);
    return 0;
}

#endif /* DS_NO_MAIN */
