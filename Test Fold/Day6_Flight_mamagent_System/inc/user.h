#ifndef _INC_USER
#define _INC_USER

// 提供必要的用户头文件支持
#include "common.h"
#include "flight.h"

/* 从 flight.h 进入 common.h 时，航班结构体可能尚未定义。 */
typedef struct FlightSystem FlightSystem;

typedef enum SubscribeStatus {
    SUB_BOOKED = 0,
    SUB_USED = 1,
    SUB_CANCELLED = 2
} SubscribeStatus;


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

/* users_head 是集合的头节点；current_user 是登录成功返回的实际用户。 */
void user_list_init(User *users_head);
User *create_user_node(const char *username, const char *password);
UserSubscribe *create_subscribe(const char *flight_number);

int user_register(User *users, const char *username, const char *password);
User *user_logIn(User *users, const char *username, const char *password);

// 用户推出登录
int user_logOut(User **current_user);
// 用户注销
//int user_del(User *users_head, User **current_user, const char *password);
// 用户预订票
int user_subScribe(FlightSystem *system, User *current_user, const char *flight_number);
// 用户取消预订
int user_del_subScribe(FlightSystem *system, User *current_user, const char *flight_number);
void user_find_flight(FlightSystem *system, const User *current_user);

/* 管理员改号、删除前检查，任何历史记录都算引用。无效参数返回 1。 */
int user_flight_is_referenced(User *users_head, const char *flight_number);

/* 仅供程序退出时调用：释放所有用户及订单，不处理仍将运行的航班库存。 */
void user_list_destroy(User *users_head, User **current_user);

#endif
