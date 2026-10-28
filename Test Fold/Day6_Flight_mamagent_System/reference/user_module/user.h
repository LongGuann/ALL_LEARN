#ifndef USER_MODULE_REFERENCE_H
#define USER_MODULE_REFERENCE_H

#include "flight.h"

typedef enum SubscribeStatus {
    SUB_BOOKED = 0,
    SUB_USED = 1,
    SUB_CANCELLED = 2
} SubscribeStatus;

/* 沿用项目现有字段名，方便逐步迁移。 */
typedef struct user {
    char userName[USERNAME_CAP];
    char passWord[PASSWORD_CAP];
    struct list_head subcribe_list;
    struct list_head list;
} User;

typedef struct user_subscribe {
    char flight_num[FLIGHT_NUMBER_CAP];
    int status;
    struct list_head list;
} UserSubscribe;

/* users_head 是集合的头节点；current_user 是登录成功返回的实际用户。 */
void user_list_init(User *users_head);
User *create_user_node(const char *username, const char *password);
UserSubscribe *create_subscribe(const char *flight_number);
int user_register(User *users_head, const char *username, const char *password);
User *user_logIn(User *users_head, const char *username, const char *password);

/* int 操作统一返回：1 成功，0 失败。退出不删除，注销会释放用户。 */
int user_logOut(User **current_user);
int user_del(User *users_head, User **current_user, const char *password);

int user_subScribe(FlightSystem *system, User *current_user,
                   const char *flight_number);
int user_del_subScribe(FlightSystem *system, User *current_user,
                       const char *flight_number);
void user_find_flight(FlightSystem *system, const User *current_user);

/* 管理员改号、删除前检查，任何历史记录都算引用。无效参数返回 1。 */
int user_flight_is_referenced(User *users_head, const char *flight_number);

/* 仅供程序退出时调用：释放所有用户及订单，不处理仍将运行的航班库存。 */
void user_list_destroy(User *users_head, User **current_user);

#endif
