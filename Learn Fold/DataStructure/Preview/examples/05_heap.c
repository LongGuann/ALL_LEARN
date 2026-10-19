/* ============================================================
 * 05 · 小顶堆（优先队列）示例
 *
 * 编译运行：
 *   gcc -std=c11 -O2 -Wall -Wextra -Wpedantic -o 05_heap 05_heap.c
 *   ./05_heap
 *
 * 堆是一棵"完全二叉树"，但不用指针存：
 *   下标 i 的父节点 = (i - 1) / 2
 *   左孩子 = 2*i + 1，右孩子 = 2*i + 2
 * 所以一个 int 数组就够了。
 *
 * 看完这个示例，你应该能回答：
 *   - 为什么堆不需要 left/right 指针？
 *   - 上浮和下沉分别在什么时候用？
 *   - 建堆为什么是 O(n)，而逐个 push 是 O(n log n)？
 *   - 取最小值是 O(1)，但 pop 之后为什么要下沉？
 * ============================================================ */
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define HEAP_MIN_CAP 4

typedef struct {
    int *data;
    size_t len;
    size_t cap;
} MinHeap;

void heap_init(MinHeap *h)
{
    h->data = NULL;
    h->len = 0;
    h->cap = 0;
}

void heap_free(MinHeap *h)
{
    free(h->data);
    h->data = NULL;
    h->len = 0;
    h->cap = 0;
}

static void swap_int(int *a, int *b)
{
    int t = *a;
    *a = *b;
    *b = t;
}

/* ------------------------------------------------------------
 * 上浮：新元素放到数组末尾，然后和父节点比较。
 * 比父节点小就交换，直到根或者不再比父节点小。
 * ------------------------------------------------------------ */
static void sift_up(MinHeap *h, size_t i)
{
    while (i > 0) {
        size_t parent = (i - 1) / 2;
        if (h->data[parent] <= h->data[i]) {
            break;
        }
        swap_int(&h->data[parent], &h->data[i]);
        i = parent;
    }
}

/* ------------------------------------------------------------
 * 下沉：根被拿走之后，把最后一个元素放到根，然后不断和
 * 较小的孩子交换，直到满足堆性质。
 *
 * 必须和"较小的孩子"换；和较大的孩子换会破坏另一棵子树。
 * ------------------------------------------------------------ */
static void sift_down(MinHeap *h, size_t i)
{
    for (;;) {
        size_t left = 2 * i + 1;
        size_t right = left + 1;
        size_t smallest = i;

        if (left < h->len && h->data[left] < h->data[smallest]) {
            smallest = left;
        }
        if (right < h->len && h->data[right] < h->data[smallest]) {
            smallest = right;
        }
        if (smallest == i) {
            break;
        }
        swap_int(&h->data[i], &h->data[smallest]);
        i = smallest;
    }
}

static int heap_reserve(MinHeap *h, size_t need)
{
    if (need <= h->cap) {
        return 0;
    }
    if (need > SIZE_MAX / sizeof *h->data) {
        return -1;
    }
    int *tmp = realloc(h->data, need * sizeof *tmp);
    if (!tmp) {
        return -1;
    }
    h->data = tmp;
    h->cap = need;
    return 0;
}

int heap_push(MinHeap *h, int value)
{
    if (h->len == h->cap) {
        if (h->cap > SIZE_MAX / 2) {
            return -1;
        }
        size_t new_cap = h->cap ? h->cap * 2 : HEAP_MIN_CAP;
        if (heap_reserve(h, new_cap) != 0) {
            return -1;
        }
    }
    size_t i = h->len++;
    h->data[i] = value;
    sift_up(h, i);
    return 0;
}
int heap_pop(MinHeap *h, int *out)
{
    if (h->len == 0) {
        return -1;
    }
    *out = h->data[0];
    h->len--;
    if (h->len > 0) {
        h->data[0] = h->data[h->len];    /* 最后一个元素搬到根 */
        sift_down(h, 0);
    }
    return 0;
}

int heap_peek(const MinHeap *h, int *out)
{
    if (h->len == 0) {
        return -1;
    }
    *out = h->data[0];
    return 0;
}

size_t heap_len(const MinHeap *h)
{
    return h->len;
}

/* ------------------------------------------------------------
 * 建堆：O(n)。
 *
 * 从最后一个非叶子节点开始，依次向前下沉。
 * 叶子本身已经是合法堆，不用处理。
 *
 * 注意：这里分配新数组，成功后再替换旧的。
 * 失败时旧堆完全不变。
 * ------------------------------------------------------------ */
int heap_build(MinHeap *h, const int *arr, size_t n)
{
    if (n == 0) {
        free(h->data);
        h->data = NULL;
        h->len = 0;
        h->cap = 0;
        return 0;
    }
    if (!arr || n > SIZE_MAX / sizeof *arr) {
        return -1;
    }
    int *p = malloc(n * sizeof *p);
    if (!p) {
        return -1;
    }
    memcpy(p, arr, n * sizeof *p);

    free(h->data);
    h->data = p;
    h->len = n;
    h->cap = n;

    /* i 从 n/2 - 1 倒着走到 0；i-- > 0 避免无符号下溢 */
    for (size_t i = n / 2; i-- > 0; ) {
        sift_down(h, i);
    }
    return 0;
}

/* ------------------------------------------------------------
 * 堆排序：原地、O(n log n)。
 *
 * 堆排序用"大顶堆"：每次把最大值换到末尾，堆缩小，
 * 最后数组就是从小到大。
 * （如果用小顶堆换到末尾，得到的是从大到小。）
 * ------------------------------------------------------------ */
static void sift_down_max(int *a, size_t len, size_t i)
{
    for (;;) {
        size_t left = 2 * i + 1;
        size_t right = left + 1;
        size_t largest = i;

        if (left < len && a[left] > a[largest]) {
            largest = left;
        }
        if (right < len && a[right] > a[largest]) {
            largest = right;
        }
        if (largest == i) {
            break;
        }
        swap_int(&a[i], &a[largest]);
        i = largest;
    }
}

void heap_sort(int *a, size_t n)
{
    if (!a || n < 2) {
        return;
    }
    for (size_t i = n / 2; i-- > 0; ) {
        sift_down_max(a, n, i);          /* 建大顶堆 */
    }
    for (size_t end = n; end > 1; ) {
        swap_int(&a[0], &a[end - 1]);    /* 最大值放到末尾 */
        end--;
        sift_down_max(a, end, 0);
    }
}

/* ------------------------------------------------------------
 * Top-K：从 n 个数里找最大的 k 个。
 *
 * 用一个大小为 k 的"小顶堆"：
 *   - 堆里保留目前最大的 k 个；
 *   - 新元素如果比堆顶大，就替换堆顶并下沉；
 *   - 最后堆里就是最大的 k 个（堆顶是其中最小的）。
 *
 * 时间 O(n log k)，空间 O(k)。比全部排序 O(n log n) 更省。
 * ------------------------------------------------------------ */
int top_k_largest(const int *a, size_t n, size_t k, int *out)
{
    if (!a || !out || k == 0 || k > n) {
        return -1;
    }
    MinHeap h;
    heap_init(&h);
    for (size_t i = 0; i < n; i++) {
        if (h.len < k) {
            if (heap_push(&h, a[i]) != 0) {
                heap_free(&h);
                return -1;
            }
        } else if (a[i] > h.data[0]) {
            h.data[0] = a[i];
            sift_down(&h, 0);
        }
    }
    for (size_t i = 0; i < k; i++) {
        heap_pop(&h, &out[i]);
    }
    heap_free(&h);
    return 0;
}

/* ------------------------------------------------------------
 * 打印辅助
 * ------------------------------------------------------------ */
void heap_print_array(const char *tag, const MinHeap *h)
{
    printf("%-20s len=%zu [", tag, h->len);
    for (size_t i = 0; i < h->len; i++) {
        printf("%s%d", i ? ", " : "", h->data[i]);
    }
    puts("]");
}

void heap_print_node(const MinHeap *h, size_t i, int depth)
{
    if (i >= h->len) {
        return;
    }
    heap_print_node(h, 2 * i + 2, depth + 1);   /* 右孩子在上 */
    for (int d = 0; d < depth; d++) {
        printf("    ");
    }
    printf("%d\n", h->data[i]);
    heap_print_node(h, 2 * i + 1, depth + 1);   /* 左孩子在下 */
}

void heap_print_shape(const MinHeap *h)
{
    heap_print_node(h, 0, 0);
}

#ifndef DS_NO_MAIN
int main(void)
{
    MinHeap h;
    heap_init(&h);

    puts("========== 1. push 与上浮 ==========");
    int values[] = { 5, 3, 8, 1, 9, 2, 7 };
    for (size_t i = 0; i < sizeof values / sizeof values[0]; i++) {
        printf("push(%d) -> ", values[i]);
        if (heap_push(&h, values[i]) != 0) {
            puts("失败");
            break;
        }
        heap_print_array("数组", &h);
    }
    puts("\n堆的树形（父节点总是不大于孩子）：");
    heap_print_shape(&h);
    puts("");
    puts("堆只保证：每个父节点 <= 它的孩子。");
    puts("它不保证左右孩子之间有序，也不保证中序有序。");

    puts("\n========== 2. pop：取最小值 + 下沉 ==========");
    int out = 0;
    printf("peek = %d\n", (heap_peek(&h, &out), out));
    puts("依次 pop（一定是从小到大）：");
    while (heap_len(&h) > 0) {
        heap_pop(&h, &out);
        printf("  pop -> %d", out);
        if (heap_len(&h) > 0) {
            printf("，剩余堆顶 = %d", h.data[0]);
        }
        putchar('\n');
    }
    printf("空堆 pop = %d（失败）\n", heap_pop(&h, &out));
    heap_free(&h);

    puts("\n========== 3. 建堆 O(n) ==========");
    int raw[] = { 9, 8, 7, 6, 5, 4, 3, 2, 1, 0 };
    heap_init(&h);
    printf("原始数组：");
    for (size_t i = 0; i < sizeof raw / sizeof raw[0]; i++) {
        printf("%s%d", i ? ", " : "", raw[i]);
    }
    putchar('\n');
    if (heap_build(&h, raw, sizeof raw / sizeof raw[0]) == 0) {
        heap_print_array("建堆后", &h);
        puts("建堆后的树形：");
        heap_print_shape(&h);
    }

    puts("\n为什么建堆是 O(n)：");
    puts("  从最后一个非叶子节点开始下沉，大部分节点在底层，");
    puts("  下沉距离很短；总工作量是 n/4*1 + n/8*2 + ... < n。");
    puts("  而逐个 push 每个都要上浮 O(log n)，总共 O(n log n)。");

    puts("\n========== 4. 堆排序 ==========");
    int sort_me[] = { 42, -7, 0, 99, -100, 5, 5, 33 };
    size_t n = sizeof sort_me / sizeof sort_me[0];
    printf("排序前：");
    for (size_t i = 0; i < n; i++) printf("%s%d", i ? ", " : "", sort_me[i]);
    putchar('\n');
    heap_sort(sort_me, n);
    printf("排序后：");
    for (size_t i = 0; i < n; i++) printf("%s%d", i ? ", " : "", sort_me[i]);
    putchar('\n');

    puts("\n========== 5. Top-K：找最大的 5 个 ==========");
    int big[] = { 17, 3, 99, 42, 8, 56, 23, 71, 5, 88, 34, 60 };
    int top[5];
    if (top_k_largest(big, sizeof big / sizeof big[0], 5, top) == 0) {
        printf("最大的 5 个（从小到大）：");
        for (int i = 0; i < 5; i++) printf("%s%d", i ? ", " : "", top[i]);
        putchar('\n');
    }

    heap_free(&h);
    return 0;
}
#endif /* DS_NO_MAIN */
