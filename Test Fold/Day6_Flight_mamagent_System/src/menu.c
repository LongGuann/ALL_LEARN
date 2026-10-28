#include "menu.h"

/* ----------菜单模块------------*/

// 航班管理系统菜单
enum MAINMENU
{
    MAIN_USER_LOGIN = 1,
    MAIN_USER_REGISTER,
    MAIN_ADMIN_LOGIN,
    MAIN_SYSTEM_EXIT,
    // MAIN_USER_FIND,
};

// 主页菜单  --> 传入参数 FlightSystem *s 
void main_menu(FlightSystem *system_head )
{
    // 初始化全局链表头）
    // if (uhead == NULL)
    // {
    //     uhead = create_user("HEAD", ""); // 创建头节点
    // }
    int choice = 0;
    while (1)
    {
        // 每次打印内清下屏幕
        system("clear");

        printf("\n====== 航班管理系统======\n");
        printf("1. 用户登录 \n");
        printf("2. 用户注册 \n");
        printf("3. 管理员登录 \n");
        printf("4. 退出系统 \n");
        // printf("5. 用户查询 \n");

        printf("请选择: ");
        if (scanf("%d", &choice) != 1)
        {
            printf("输入无效, 返回上一级菜单。\n");
            return;
        }
        getchar(); // 清除输入缓冲区中的换行符

        switch (choice)
        {
        case MAIN_USER_LOGIN:
            system("clear");
            printf("欢迎进入用户登陆！ \n");
            //user_login_menu(s);
            break;
        case MAIN_USER_REGISTER:
            // TODO: 用户注册
            system("clear");
            printf("欢迎进入用户注册！\n");
            sleep(1);
            //user_register_menu(s);
            break;
        case MAIN_ADMIN_LOGIN:
            // TODO: 管理员登录
            system("clear");
            printf("欢迎进入管理员登陆！\n");
            //admin_login_menu(s);
            break;
        case MAIN_SYSTEM_EXIT:
            return;
            break;
        default:
            break;
        }
    }
}

// 用户登录菜单
void user_login_menu(void) {
    printf("用户登录菜单");
}

// 用户注册菜单
void user_register_menu(void) {
    printf("用户注册菜单");
}

// 管理员登录菜单
void admin_login_meun(void) {
    printf("管理员登录菜单");
}

