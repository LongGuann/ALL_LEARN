#ifndef _INC_USER
#define _INC_USER

// 提供必要的用户头文件支持
#include "common.h"

// 用户信息表
typedef struct user
{
    char userName[USERNAME_CAP];     // 用户名
    char passWord[PASSWORD_CAP];     // 用户密码

    struct list_head subcribe_list; // 订阅链表头
    struct list_head list;          // 头链表
} User;

// 用户航班信息
typedef struct user_subscribe
{
    char flight_num[FLIGHT_NUMBER_CAP];      // 已经预订的航班号
    int status;            // 用户航班状态标志位  0-->预订 || 1-->已使用 || 2--->已取消
    struct list_head list; // 链表关系指针 ----> 把用户信息和用户航班进行关联
} UserSubscribe;

User *create_user_node(const char *username, const char *password);
UserSubscribe *create_subscribe(const char *flight_number);

int user_register(User *users, const char *username, const char *password);
User *user_logIn(User *users, const char *username, const char *password);
int user_logOut(User *users, const char *username, const char *password);
// 用户注销
int user_del(User *users, const char *username, const char *password);

int user_subScribe(User *users, const char *flight_number);
int user_del_subScribe(User *users, const char *flight_number);
int user_find_flight(User *users);

#endif
