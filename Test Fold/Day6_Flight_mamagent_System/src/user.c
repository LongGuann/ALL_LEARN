#include "user.h"

/* ---------用户模块 --------*/

// 创建新的用户节点 ----> 参数一: 用户名 || 参数二: 用户密码
User *create_user_node(const char *username, const char *password) {
    User *newUserNode = malloc(sizeof(User));    // 为用户节点申请空间
    if(newUserNode == NULL) {
        printf("create_user_node is failed\n");
        return NULL;
    }

    strncpy(newUserNode->userName, username, sizeof(newUserNode->userName) - 1);    // 将用户节点数据传入新建节点
    strncpy(newUserNode->passWord, password, sizeof(newUserNode->passWord) - 1);

    INIT_LIST_HEAD(&newUserNode->subcribe_list);    // 把新用户节点内部的两个“内核链表头”初始化为空链表
    INIT_LIST_HEAD(&newUserNode->list);

    return newUserNode;                 // 回传新建用户节点
}

// 创建用户预订记录 ---> 参数传入飞行航班号
UserSubscribe *create_subscribe(const char *flight_number) {
    UserSubscribe *userSubscribe = malloc (sizeof(UserSubscribe));
    if(userSubscribe == NULL) {
        printf("create_user_subscirbe is falied\n");
        return NULL;
    }

    strncpy(userSubscribe->flight_num, flight_number, sizeof(userSubscribe->flight_num) - 1);
    userSubscribe->status = 0;  // 表示已经被预订

    INIT_LIST_HEAD(&userSubscribe->list);

    return userSubscribe;
}

// 用户注册
int user_register(User *users, const char *username, const char *password) {
    printf("用户'%s'注册成功! ", username);
    return 1;
}

// 用户登录
int user_logIn(User *users, const char *username, const char *password) {
    printf("\n");
    return 0;
}

// 用户注销
int user_logOut(User *users, const char *username, const char *password) {

}

// 用户航班预订
int user_subScribe(User *users, const char *flight_number) {

}

// 用户航班取消预订
int user_del_subScribe(User *users, const char *fligh_number) {

}

// 用户航班查询
int user_find_flight(User *users) {

}

//
