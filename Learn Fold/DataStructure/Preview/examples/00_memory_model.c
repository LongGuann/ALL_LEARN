/* ============================================================
 * 00 · 内存模型与复杂度（观察型示例）
 *
 * 编译运行：
 *   gcc -std=c11 -O2 -Wall -Wextra -Wpedantic -o 00_memory_model 00_memory_model.c
 *   ./00_memory_model
 *
 * 这个程序不实现任何数据结构。它只做一件事：
 * 把后面所有数据结构都会用到的 C 语言事实，亲手打印出来给你看。
 *
 * 看的时候注意：
 *   1. 地址的具体数值每次运行都可能不同（ASLR），要看的是"相对关系"；
 *   2. 每个小节都标了"结论"，先猜再跑，差别才记得住；
 *   3. 想改就改：把 N 改大、把结构体成员换顺序，再跑一遍。
 * ============================================================ */
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

/* ------------------------------------------------------------
 * 第 1 节：四块内存
 *
 * C 程序里的数据大致住在这几个地方：
 *   - 全局/静态区：程序启动时分配，结束时回收；
 *   - 栈：函数调用时自动分配，返回时自动回收；
 *   - 堆：malloc 分配，必须自己 free；
 *   - 只读区：字符串字面量等，不能写。
 *
 * 结论：栈和堆是两片完全不同的区域，地址差得很远；
 *       栈上的东西函数一返回就没了，堆上的东西会一直活到你 free。
 * ------------------------------------------------------------ */

static int g_initialized = 42;   /* 已初始化全局变量：.data */
static int g_zero;               /* 未初始化全局变量：.bss  */

static void show_four_regions(void)
{
    int stack_var = 7;
    int *heap_var = malloc(sizeof *heap_var);

    if (!heap_var) {
        puts("malloc 失败，跳过这一节");
        return;
    }
    *heap_var = 99;

    printf("全局（已初始化） &g_initialized = %p\n", (void *)&g_initialized);
    printf("全局（未初始化） &g_zero        = %p\n", (void *)&g_zero);
    printf("栈               &stack_var    = %p\n", (void *)&stack_var);
    printf("堆               heap_var      = %p\n", (void *)heap_var);
    printf("只读区           \"hello\"      = %p\n", (const void *)"hello");

    printf("\n栈上的值：%d，堆上的值：%d\n", stack_var, *heap_var);
    printf("栈地址和堆地址通常相差很远（不是同一片区域）。\n");

    free(heap_var);              /* 堆：谁 malloc，谁 free */
}

/* ------------------------------------------------------------
 * 第 2 节：数组就是一段连续内存
 *
 * 结论：a[i] 等价于 *(a + i)；
 *       &a[i] 和 &a[0] 相差 i * sizeof(int) 个字节；
 *       可以算 a + n（最后一个元素再往后一格），但不能解引用它。
 * ------------------------------------------------------------ */

static void show_array_layout(void)
{
    int a[5] = { 10, 20, 30, 40, 50 };

    puts("下标   地址                 值");
    for (int i = 0; i < 5; i++) {
        printf("a[%d]  %p   %d\n", i, (void *)&a[i], a[i]);
    }

    printf("\n&a[1] - &a[0] = %td 个 int，也就是 %td 字节\n",
           &a[1] - &a[0], (char *)&a[1] - (char *)&a[0]);
    printf("*(a + 3) = %d（和 a[3] 完全一样）\n", *(a + 3));

    int *end = a + 5;            /* one-past-end：合法地"算"出来 */
    printf("end - a = %td（元素个数）\n", end - a);
    printf("end 可以比较、可以参与减法，但 *end 是越界读取，不能做。\n");
}

/* ------------------------------------------------------------
 * 第 3 节：结构体的成员不是"想放哪就放哪"
 *
 * 编译器为了让每个成员都对齐到合适的地址，会在成员之间塞填充字节。
 * 结论：sizeof(struct) 可能大于成员之和；把大的成员放前面通常更省空间；
 *       offsetof 能告诉你成员的真实偏移。
 * ------------------------------------------------------------ */

struct Mixed {
    char c;          /* 偏移 0 */
    int  i;          /* 偏移 4：前面塞了 3 个填充字节 */
    char d;          /* 偏移 8 */
};

struct Reordered {
    int  i;          /* 偏移 0 */
    char c;          /* 偏移 4 */
    char d;          /* 偏移 5 */
};                   /* 末尾再填充到 4 的倍数，总大小 8 */

static void show_struct_layout(void)
{
    printf("sizeof(struct Mixed)      = %zu，成员之和 = %zu\n",
           sizeof(struct Mixed), sizeof(char) + sizeof(int) + sizeof(char));
    printf("  offsetof(c) = %zu, offsetof(i) = %zu, offsetof(d) = %zu\n",
           offsetof(struct Mixed, c), offsetof(struct Mixed, i),
           offsetof(struct Mixed, d));

    printf("sizeof(struct Reordered)  = %zu，成员之和 = %zu\n",
           sizeof(struct Reordered),
           sizeof(int) + sizeof(char) + sizeof(char));
    printf("  offsetof(i) = %zu, offsetof(c) = %zu, offsetof(d) = %zu\n",
           offsetof(struct Reordered, i), offsetof(struct Reordered, c),
           offsetof(struct Reordered, d));

    printf("_Alignof(int) = %zu, _Alignof(char) = %zu\n",
           (size_t)_Alignof(int), (size_t)_Alignof(char));
    puts("同样的成员，换个顺序就从 12 字节变成 8 字节。");
}

/* ------------------------------------------------------------
 * 第 4 节：堆内存的生命周期与所有权
 *
 * make_greeting 里 malloc 的内存，函数返回后仍然有效 ——
 * 但"仍然有效"不等于"有人负责 free"。所有权必须由调用者接手。
 * ------------------------------------------------------------ */

static char *make_greeting(const char *name)
{
    size_t need = strlen(name) + 8;       /* "Hello, " + name + '\0' */
    char *p = malloc(need);
    if (!p) {
        return NULL;                      /* 失败：没有内存可交出去 */
    }
    snprintf(p, need, "Hello, %s", name);
    return p;
}

static void show_heap_lifetime(void)
{
    char *msg = make_greeting("Data Structures");
    if (!msg) {
        puts("malloc 失败");
        return;
    }
    printf("函数返回后仍然能读：%s\n", msg);
    printf("这块内存在堆上：%p\n", (void *)msg);
    free(msg);                            /* 调用者接手所有权，用完整释放 */
    msg = NULL;                           /* 置空，避免以后误用 */
    puts("free 之后把指针置 NULL：悬空指针至少不会那么容易被误用。");
}

/* ------------------------------------------------------------
 * 第 5 节：realloc 的返回值必须接住
 *
 * realloc 可能原地扩展，也可能搬到新地址。
 * 如果直接写 p = realloc(p, ...)，一旦失败，旧的那块内存就丢了（泄漏），
 * p 也变成了 NULL。
 * ------------------------------------------------------------ */

static void show_realloc(void)
{
    size_t n = 4;
    int *v = malloc(n * sizeof *v);
    if (!v) {
        return;
    }
    for (size_t i = 0; i < n; i++) {
        v[i] = (int)i;
    }

    uintptr_t before = (uintptr_t)v;      /* realloc 之后旧指针值不可再用 */
    size_t new_n = 1024;
    int *tmp = realloc(v, new_n * sizeof *tmp);
    if (!tmp) {
        free(v);                          /* 失败：原来的 v 还在，得自己收尾 */
        return;
    }
    v = tmp;

    printf("realloc 前地址：0x%lx\n", (unsigned long)before);
    printf("realloc 后地址：%p（%s）\n", (void *)v,
           (uintptr_t)v == before ? "原地扩展" : "搬家了，旧地址已失效");
    printf("扩容后 v[3] 仍然是 %d（realloc 会保留旧内容）\n", v[3]);
    printf("新扩容出来的部分没有初始化，读之前必须先写。\n");
    free(v);
}

/* ------------------------------------------------------------
 * 第 6 节：缓存 —— 为什么"复杂度一样"却快慢差很多
 *
 * 二维数组按行访问是连续的；按列访问每次跳一整行。
 * 两者都是 O(N²)，但按列会把缓存用得很差。
 *
 * 结论：Big-O 只数"操作数量"，不数"每次操作有多贵"。
 *       数据结构设计里，内存是否连续经常比多几次循环更重要。
 * ------------------------------------------------------------ */

#define CACHE_N 2048

static void show_cache_effect(void)
{
    size_t total = (size_t)CACHE_N * CACHE_N;
    int *m = malloc(total * sizeof *m);
    if (!m) {
        puts("内存不够，跳过缓存实验");
        return;
    }

    for (size_t r = 0; r < CACHE_N; r++) {
        for (size_t c = 0; c < CACHE_N; c++) {
            m[r * CACHE_N + c] = (int)(r + c);
        }
    }

    volatile long long sink = 0;

    clock_t t0 = clock();
    long long row_sum = 0;
    for (size_t r = 0; r < CACHE_N; r++) {
        for (size_t c = 0; c < CACHE_N; c++) {
            row_sum += m[r * CACHE_N + c];       /* 一行一行扫：连续 */
        }
    }
    clock_t t1 = clock();
    sink = row_sum;

    long long col_sum = 0;
    for (size_t c = 0; c < CACHE_N; c++) {
        for (size_t r = 0; r < CACHE_N; r++) {
            col_sum += m[r * CACHE_N + c];       /* 一列一列扫：每次跳一行 */
        }
    }
    clock_t t2 = clock();
    sink = col_sum;

    double row_ms = 1000.0 * (double)(t1 - t0) / CLOCKS_PER_SEC;
    double col_ms = 1000.0 * (double)(t2 - t1) / CLOCKS_PER_SEC;

    printf("%d x %d 的 int 矩阵（%zu MB）\n", CACHE_N, CACHE_N,
           total * sizeof *m / (1024 * 1024));
    printf("按行求和：%8.2f ms（结果 %lld）\n", row_ms, row_sum);
    printf("按列求和：%8.2f ms（结果 %lld）\n", col_ms, col_sum);
    printf("列优先慢约 %.1f 倍 —— 循环次数完全一样，差在缓存。\n",
           col_ms > 0.0 ? col_ms / (row_ms > 0.0 ? row_ms : 0.001) : 0.0);
    printf("（sink = %lld，防止编译器把求和优化掉）\n", sink);

    free(m);
}

/* ------------------------------------------------------------
 * 第 7 节：O(n) 到底在数什么
 *
 * 在 2^20 个有序整数里找一个数：
 *   线性查找最多看 2^20 次；
 *   二分查找最多看 20 次。
 * ------------------------------------------------------------ */

static void show_complexity(void)
{
    const size_t n = (size_t)1 << 20;
    int *a = malloc(n * sizeof *a);
    if (!a) {
        return;
    }
    for (size_t i = 0; i < n; i++) {
        a[i] = (int)i;                       /* 已经有序 */
    }

    int target = (int)(n - 1);               /* 最坏情况：最后一个 */
    size_t linear_steps = 0;
    for (size_t i = 0; i < n; i++) {
        linear_steps++;
        if (a[i] == target) {
            break;
        }
    }

    size_t lo = 0, hi = n;                   /* 左闭右开 */
    size_t binary_steps = 0;
    while (lo < hi) {
        size_t mid = lo + (hi - lo) / 2;     /* 不写 (lo + hi) / 2 */
        binary_steps++;
        if (a[mid] == target) {
            break;
        } else if (a[mid] < target) {
            lo = mid + 1;
        } else {
            hi = mid;
        }
    }

    printf("n = %zu\n", n);
    printf("线性查找：%zu 次比较\n", linear_steps);
    printf("二分查找：%zu 次比较\n", binary_steps);
    printf("n 翻倍时，线性翻倍，二分只多 1 次。\n");

    free(a);
}

/* ------------------------------------------------------------
 * 第 8 节：无符号数的回绕
 *
 * size_t 是无符号的，减到 0 以下不会变成负数，而是回绕成一个巨大的数。
 * 结论：用 size_t 做下标时，"i >= 0" 这种判断永远为真；
 *       循环倒着走要特别小心。
 * ------------------------------------------------------------ */

static void show_unsigned_wrap(void)
{
    size_t zero = 0;
    printf("size_t 0 - 1 = %zu（不是 -1）\n", zero - 1);
    printf("SIZE_MAX      = %zu\n", SIZE_MAX);

    size_t lo = SIZE_MAX / 2 + 1;
    size_t hi = SIZE_MAX;
    printf("(lo + hi) / 2 = %zu（溢出后算出的 mid 已经不对了）\n",
           (lo + hi) / 2);
    printf("lo + (hi - lo) / 2 = %zu（这样写不会溢出）\n",
           lo + (hi - lo) / 2);

    size_t count = 5;
    size_t bytes = count * sizeof(int);
    printf("5 * sizeof(int) = %zu\n", bytes);
    printf("SIZE_MAX / 2 * sizeof(int) = %zu（乘法也会回绕）\n",
           (SIZE_MAX / 2) * sizeof(int));
    puts("所以扩容时不能只写 cap * 2，要先检查是否已经超过 SIZE_MAX / 2。");
}

int main(void)
{
    puts("========== 1. 四块内存 ==========");
    show_four_regions();

    puts("\n========== 2. 数组布局 ==========");
    show_array_layout();

    puts("\n========== 3. 结构体布局 ==========");
    show_struct_layout();

    puts("\n========== 4. 堆的生命周期 ==========");
    show_heap_lifetime();

    puts("\n========== 5. realloc ==========");
    show_realloc();

    puts("\n========== 6. 缓存效应 ==========");
    show_cache_effect();

    puts("\n========== 7. 复杂度 ==========");
    show_complexity();

    puts("\n========== 8. 无符号回绕 ==========");
    show_unsigned_wrap();

    return 0;
}
