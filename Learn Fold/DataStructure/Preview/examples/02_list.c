/* ============================================================
 * 02 · 链表示例
 *
 * 编译运行：
 *   gcc -std=c11 -O2 -Wall -Wextra -Wpedantic -o 02_list 02_list.c
 *   ./02_list
 *
 * 这里用的是"哨兵头节点"（dummy head）：
 *   链表结构体里直接嵌一个不存数据的 Node，它的 next 指向第一个真实节点。
 * 好处：头插、头删、在任意位置插入，都不需要单独处理"改 head 指针"。
 *
 * 看完这个示例，你应该能回答：
 *   - 为什么 free 一个链表时必须先保存 next？
 *   - 反转链表的三根指针分别指向哪？
 *   - 为什么删除节点用 Node ** 可以省掉 prev？
 *   - 为什么链表节点不是连续存放的？
 * ============================================================ */
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>

typedef struct Node {
    int value;
    struct Node *next;
} Node;

typedef struct {
    Node head;          /* 哨兵：head.value 不用，head.next 是第一个真实节点 */
    size_t len;
} IntList;

void list_init(IntList *l)
{
    l->head.value = 0;          /* 哨兵的值没有意义，写成 0 只是好调试 */
    l->head.next = NULL;
    l->len = 0;
}

/* ------------------------------------------------------------
 * 释放：先保存 next，再 free 当前节点。
 * 顺序反了就是 use-after-free。
 *
 * 这里用循环而不是递归：递归 free 需要 O(n) 的调用栈，
 * 一百万节点的链表会直接爆栈。
 * ------------------------------------------------------------ */
void list_free(IntList *l)
{
    Node *p = l->head.next;
    while (p) {
        Node *next = p->next;       /* 先保存下一站 */
        free(p);                    /* 再拆当前节点 */
        p = next;
    }
    l->head.next = NULL;
    l->len = 0;
}

static Node *node_new(int value)
{
    Node *n = malloc(sizeof *n);
    if (!n) {
        return NULL;
    }
    n->value = value;
    n->next = NULL;
    return n;
}

int list_push_front(IntList *l, int value)
{
    Node *n = node_new(value);
    if (!n) {
        return -1;
    }
    n->next = l->head.next;
    l->head.next = n;
    l->len++;
    return 0;
}

/* 尾插：没有 tail 指针，只能从头走到尾，O(n)。 */
int list_push_back(IntList *l, int value)
{
    Node *n = node_new(value);
    if (!n) {
        return -1;
    }
    Node *p = &l->head;
    while (p->next) {
        p = p->next;
    }
    p->next = n;
    l->len++;
    return 0;
}

/* 在 idx 处插入，idx 合法范围 [0, len]。 */
int list_insert(IntList *l, size_t idx, int value)
{
    if (idx > l->len) {
        return -1;
    }
    Node *prev = &l->head;
    for (size_t i = 0; i < idx; i++) {
        prev = prev->next;
    }
    Node *n = node_new(value);
    if (!n) {
        return -1;
    }
    n->next = prev->next;
    prev->next = n;
    l->len++;
    return 0;
}

/* 删除 idx 处节点，idx 合法范围 [0, len)。 */
int list_remove(IntList *l, size_t idx)
{
    if (idx >= l->len) {
        return -1;
    }
    Node *prev = &l->head;
    for (size_t i = 0; i < idx; i++) {
        prev = prev->next;
    }
    Node *victim = prev->next;
    prev->next = victim->next;
    free(victim);
    l->len--;
    return 0;
}

int list_get(const IntList *l, size_t idx, int *out)
{
    if (idx >= l->len) {
        return -1;
    }
    const Node *p = l->head.next;
    for (size_t i = 0; i < idx; i++) {
        p = p->next;
    }
    *out = p->value;
    return 0;
}

size_t list_find(const IntList *l, int value)
{
    size_t i = 0;
    for (const Node *p = l->head.next; p; p = p->next, i++) {
        if (p->value == value) {
            return i;
        }
    }
    return l->len;
}

size_t list_len(const IntList *l)
{
    return l->len;
}

/* ------------------------------------------------------------
 * 反转：三根指针 prev / cur / next。
 *
 * 初始：prev = NULL, cur = head.next
 * 每步：先存 next，再让 cur->next 指向 prev，然后 prev/cur 一起前移。
 * 结束：prev 指向原来的尾节点，也就是新的第一个节点。
 * ------------------------------------------------------------ */
int list_reverse(IntList *l)
{
    Node *prev = NULL;
    Node *cur = l->head.next;
    while (cur) {
        Node *next = cur->next;
        cur->next = prev;
        prev = cur;
        cur = next;
    }
    l->head.next = prev;
    return 0;
}

/* ------------------------------------------------------------
 * 用"指针的指针"删除第一个值为 value 的节点。
 *
 * pp 指向"指向当前节点的那个指针"：
 *   - 一开始 pp = &l->head.next
 *   - 如果删的是第一个节点，*pp 就是 head.next，直接改它
 *   - 否则 *pp 是前一个节点的 next
 * 这样不需要 prev，也不需要特判头节点。
 * ------------------------------------------------------------ */
int list_remove_value(IntList *l, int value)
{
    Node **pp = &l->head.next;
    while (*pp) {
        Node *cur = *pp;
        if (cur->value == value) {
            *pp = cur->next;        /* 让"指向它的指针"跳过它 */
            free(cur);
            l->len--;
            return 1;
        }
        pp = &cur->next;            /* 走到下一个"指向节点的指针" */
    }
    return 0;
}

void list_print(const char *tag, const IntList *l)
{
    printf("%-18s len=%zu [", tag, l->len);
    size_t i = 0;
    for (const Node *p = l->head.next; p; p = p->next, i++) {
        printf("%s%d", i ? " -> " : "", p->value);
    }
    puts("]");
}

#ifndef DS_NO_MAIN
int main(void)
{
    puts("========== 1. 空链表与哨兵 ==========");
    IntList l;
    list_init(&l);
    printf("head.next = %p, len = %zu\n", (void *)l.head.next, l.len);
    puts("哨兵节点就在结构体里，不需要 malloc，也不存数据。");

    puts("\n========== 2. 头插与尾插 ==========");
    for (int i = 1; i <= 5; i++) {
        list_push_front(&l, i);       /* 5 4 3 2 1 */
    }
    list_print("头插 1..5", &l);

    for (int i = 6; i <= 10; i++) {
        list_push_back(&l, i);        /* 5 4 3 2 1 6 7 8 9 10 */
    }
    list_print("再尾插 6..10", &l);

    puts("\n注意：头插 O(1)，尾插 O(n) —— 因为要走到最后一个节点。");
    puts("加一个 tail 指针可以把尾插降到 O(1)，但删除尾节点时又要重新找 tail。");

    puts("\n========== 3. 插入与删除 ==========");
    list_insert(&l, 0, 100);          list_print("头插 100", &l);
    list_insert(&l, 5, 200);          list_print("下标 5 插 200", &l);
    list_insert(&l, l.len, 300);      list_print("尾部插 300", &l);

    list_remove(&l, 0);               list_print("删除下标 0", &l);
    list_remove(&l, 4);               list_print("删除下标 4", &l);
    list_remove(&l, l.len - 1);       list_print("删除最后一个", &l);

    puts("\n========== 4. 节点在内存里是分散的 ==========");
    Node *p = l.head.next;
    for (int i = 0; i < 5 && p; i++, p = p->next) {
        printf("第 %d 个节点：%p  值=%d\n", i, (void *)p, p->value);
    }
    puts("节点地址之间的差不是 sizeof(Node)：每次 malloc 的位置由分配器决定。");
    printf("sizeof(Node) = %zu 字节（int + 8 字节指针 + 对齐）\n",
           sizeof(Node));

    puts("\n========== 5. 反转 ==========");
    list_print("反转前", &l);
    list_reverse(&l);
    list_print("反转后", &l);
    list_reverse(&l);
    list_print("再反转回来", &l);

    puts("\n========== 6. 指针的指针：删除指定值 ==========");
    list_print("删除前", &l);
    int target = 7;
    if (list_remove_value(&l, target)) {
        printf("删除了值为 %d 的节点\n", target);
    } else {
        printf("没找到值为 %d 的节点\n", target);
    }
    list_print("删除后", &l);

    puts("\n========== 7. free 的顺序 ==========");
    Node *first = l.head.next;
    printf("先记下第一个节点：%p\n", (void *)first);
    if (l.len > 1) {
        list_remove(&l, 0);           /* 这个节点可能就是 first */
        puts("删除第一个节点后，first 指向的节点已经 free。");
        puts("如果 free 前没保存 next，就再也走不到后面的节点 —— 整条链泄漏。");
        puts("（这里不再解引用 first，只把它当作一个地址值看。）");
    }
    list_free(&l);
    printf("free 之后：head.next=%p len=%zu\n",
           (void *)l.head.next, l.len);
    return 0;
}
#endif /* DS_NO_MAIN */
