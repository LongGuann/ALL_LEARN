/* ============================================================
 * 练习 5 的参考实现
 *
 * 想把这份跑起来：python3 tools/check.py ex5 --reference
 * ============================================================ */
#include <stddef.h>
#include <stdlib.h>

typedef struct {
    int   *data;
    size_t len;
    size_t cap;
} IntVec;

#define VEC_MIN_CAP 4

/* ------------------------------------------------------------
 * 任务 A：初始化。
 * cap 传 0 或者很小的数时，统一抬到最小容量 —— 省得后面
 * 每次 push 都要扩容。这个决定写在注释里，别人（和一周后的你）
 * 才知道为什么 cap 可能比你要的大。
 * ------------------------------------------------------------ */
int vec_init(IntVec *v, size_t cap) {
    if (cap < VEC_MIN_CAP) cap = VEC_MIN_CAP;
    v->data = malloc(cap * sizeof *v->data);
    if (v->data == NULL) return 0;
    v->len = 0;
    v->cap = cap;
    return 1;
}

/* ------------------------------------------------------------
 * 任务 B：push。
 *
 * 扩容失败时直接 return 0 —— 注意这时候 v->data / v->len / v->cap
 * 一个都没动，所以原来的数据完好无损。这就是"不破坏原状态"的写法，
 * 也就是 Day2 练习3 里"先接住 realloc 的返回值"那个坑的完整版。
 * ------------------------------------------------------------ */
int vec_push(IntVec *v, int x) {
    if (v->len == v->cap) {                 /* 满了，扩容 */
        size_t ncap = v->cap == 0 ? VEC_MIN_CAP : v->cap * 2;
        int *nd = realloc(v->data, ncap * sizeof *nd);
        if (nd == NULL) return 0;           /* 失败：v 保持原样 */
        v->data = nd;
        v->cap  = ncap;
    }
    v->data[v->len++] = x;
    return 1;
}

/* ------------------------------------------------------------
 * 任务 C：释放。
 * 归零是为了让"已经释放过"这件事看得见 —— 万一后面又误用，
 * data 是 NULL 会立刻崩，而不是悄悄读写一块已经还回去的内存。
 * ------------------------------------------------------------ */
void vec_free(IntVec *v) {
    free(v->data);
    v->data = NULL;
    v->len = 0;
    v->cap = 0;
}

/* ------------------------------------------------------------
 * 任务 D：递归求和。
 *
 * 和练习 3 的回文一样，拆成两层：真正递归的是 sum_from，
 * 它只管"a 开头的 n 个元素"；vec_sum_rec 只是壳。
 * 这样递归函数的参数表就干净了（不需要带着整个结构体递归）。
 * ------------------------------------------------------------ */
static long sum_from(const int *a, size_t n) {
    if (n == 0) return 0;                   /* 出口：没元素了 */
    return (long)a[0] + sum_from(a + 1, n - 1);
}

long vec_sum_rec(const IntVec *v) {
    return sum_from(v->data, v->len);
}

/* ------------------------------------------------------------
 * 任务 E：回调统计。
 * ------------------------------------------------------------ */
size_t vec_count_if(const IntVec *v, int (*pred)(int)) {
    size_t count = 0;
    for (size_t i = 0; i < v->len; i++) {
        if (pred(v->data[i])) count++;
    }
    return count;
}

/* ------------------------------------------------------------
 * 任务 F：排序就是转交给 qsort。
 * 三个参数分别是：数据首地址、元素个数、每个元素多大。
 * ------------------------------------------------------------ */
void vec_sort(IntVec *v, int (*cmp)(const void *, const void *)) {
    qsort(v->data, v->len, sizeof *v->data, cmp);
}
