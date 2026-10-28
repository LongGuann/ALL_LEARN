#ifndef _INC_MENU
#define _INC_MENU

// 提供必要的菜单头文件支持
#include "common.h"
#include "user.h"
#include "flight.h"
#include "admin.h"

// 主菜单
void main_menu(FlightSystem *s );

// 用户登录菜单
void user_login_menu(void);

// 用户注册菜单
void user_register_menu(void);

// 管理员登录菜单
void admin_login_meun(void);

#endif