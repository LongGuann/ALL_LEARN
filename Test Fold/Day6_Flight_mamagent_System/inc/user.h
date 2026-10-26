#ifndef _INC_USER
#define _INC_USER

// 提供必要的用户头文件支持
#include "common.h"

// 用户信息表
typedef struct user
{
    char *userName;     // 用户名
    char *passWord;     // 用户密码

    struct list_head subcribe_list; // 订阅链表头
    struct list_head list;          // 头链表
} User;

// 用户航班信息
typedef struct user_subscribe
{
    char *flight_num;      // 已经预订的航班号
    int status;            // 用户航班状态标志位  0-->预订 || 1-->已使用 || 2--->已取消
    struct list_head list; // 链表关系指针 ----> 把用户信息和用户航班进行关联
} UserSubscribe;



#endif
