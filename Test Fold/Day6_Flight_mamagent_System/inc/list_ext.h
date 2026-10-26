#ifndef _INC_LIST_EXT
#define _INC_LIST_EXT

// 在 kernel_list.h 之上补充常用接口，原文件不做改动

#include "kernel_list.h"

// 取第一个元素，调用前须保证链表非空
#define list_first_entry(head, type, member) \
    list_entry((head)->next, type, member)

// 取第一个元素，空链表返回 NULL，可直接当条件用
#define list_first_entry_or_null(head, type, member)                 \
    ({                                                              \
        struct list_head *head__ = (head);                          \
        struct list_head *pos__ = head__->next;                     \
        (pos__ == head__) ? (type *)0 : list_entry(pos__, type, member); \
    })

// 取最后一个元素，调用前须保证链表非空
#define list_last_entry(head, type, member) \
    list_entry((head)->prev, type, member)

// 统计节点个数，O(n)，不改动链表
static inline int list_count_nodes(struct list_head *head)
{
    struct list_head *p;
    int n = 0;

    for (p = head->next; p != head; p = p->next)
        n++;

    return n;
}

// 反向按类型遍历；循环中若要删除节点，改用正向的 list_for_each_entry_safe
#define list_for_each_entry_reverse(pos, head, member)           \
    for (pos = list_entry((head)->prev, typeof(*pos), member);   \
         &pos->member != (head);                                 \
         pos = list_entry(pos->member.prev, typeof(*pos), member))

#endif
