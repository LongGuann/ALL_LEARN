#ifndef _INC_MENU
#define _INC_MENU

#include "common.h"


/* 学习用管理员账号，可在编译时通过 -D 覆盖，不属于普通用户链表。 */
#ifndef MENU_ADMIN_USERNAME
#define MENU_ADMIN_USERNAME "admin"
#endif
#ifndef MENU_ADMIN_PASSWORD
#define MENU_ADMIN_PASSWORD "admin123"
#endif

/* 航班系统由调用者初始化和释放；主菜单维护用户集合，返回时释放用户和订单。
 * 当前版本只保存内存数据。任意输入处遇到 EOF（Ctrl+D）均逐层返回并退出。
 */
void main_menu(FlightSystem *system);

/* users_head 必须是通过 user_list_init 初始化的集合头节点。 */
void user_register_menu(User *users_head);
void user_login_menu(FlightSystem *system, User *users_head);

/* current_user 是登录成功返回的实际用户；返回主菜单即退出登录。 */
void user_menu(FlightSystem *system, User *current_user);

/* 校验管理员身份后进入管理菜单，使用用户集合检查航班的订单引用。 */
void admin_login_menu(FlightSystem *system, User *users_head);

/* 查询所有匹配结果，不改变航班数据。 */
void flight_query_menu(FlightSystem *system);

#endif
