#include "user.h"

/* ---------用户模块 --------*/

// 创建新的用户节点 ----> 参数一: 用户名 || 参数二: 用户密码
User *create_user_node(const char *username, const char *password) {
    User *newUserNode = malloc(sizeof(User));    // 为用户节点申请空间
    if(newUserNode == NULL) {
        printf("create_user_node is failed\n");
        return NULL;
    }

    if(username == NULL || password == NULL) {
        printf("注册参数无效\n");
        return 0;
    }

    // 向新用户节点写入数据   // snprintf() 按数组容量写入，并在这里保证字符串正确结束
   snprintf(newUserNode->userName,
         sizeof newUserNode->userName,
         "%s", username);

    snprintf(newUserNode->passWord,
         sizeof newUserNode->passWord,
         "%s", password);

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

    // strncpy(userSubscribe->flight_num, flight_number, sizeof(userSubscribe->flight_num) - 1);
    snprintf(userSubscribe->flight_num,
         sizeof userSubscribe->flight_num,
         "%s", flight_number);
    userSubscribe->status = 0;  // 表示已经被预订

    INIT_LIST_HEAD(&userSubscribe->list);

    return userSubscribe;
}

// 用户注册
int user_register(User *users_head, const char *username, const char *password) {

    if(username == NULL || password == NULL || users_head == NULL) {
        printf("注册参数无效\n");
        return 0;
    }

    if (username[0] == '\0' || password[0] == '\0') {
        printf("用户名或密码不能为空。\n");
        return 0;
    }

    if(strlen(username) >= USERNAME_CAP ||
       strlen(password) >= PASSWORD_CAP) {
        printf("用户名或密码长度不合规\n");
        return 0;
    }

    User *pos;
    list_for_each_entry(pos, &(users_head->list), list) {
        if(strcmp(pos->userName, username) == 0) {
            printf("用户名已存在 \n");
            return 0;
        }
    }

    User *new_user = create_user_node(username, password);
    if(new_user == NULL) {
        printf("用户创建失败\n");
        return 0;
    }

    // 用户创建成功后将用户加入用户链表中
    list_add_tail(&new_user->list, &users_head->list);

    printf("用户%s注册成功!\n", new_user->userName);
    return 1;
}



// 用户登录
User *user_logIn(User *users_head, const char *username, const char *password) {

    if(users_head == NULL || username == NULL || password == NULL) {
        printf("登录参数无效\n");
        return NULL;
    }

    if (username[0] == '\0' || password[0] == '\0' ||
        strlen(username) >= USERNAME_CAP ||
        strlen(password) >= PASSWORD_CAP) {
        printf("用户名或密码格式无效。\n");
        return NULL;
    }
    
    User *pos;
    list_for_each_entry(pos, &(users_head->list), list) {
        if(strcmp(pos->userName, username) == 0 && strcmp(pos->passWord, password) == 0) {
            printf("用户%s登录成功\n", pos->userName);
            return pos;
        }
    }
    printf("用户名或密码错误\n");
    return NULL;
 
}

// 用户退出登录
int user_logOut(User *users, const char *username, const char *password) {
    // 暂未使用参数
    (void)users;
    (void)username;
    (void)password;

    printf("注销功能尚未实现。\n");     // 用户退出登录可以参考用户登录后, current_user = NULL; ---> 用户仍然保留在注册链表当中, 之后可以再次登录
    return 0;
}

// 用户注销
int user_del(User *users, const char *username, const char *password) {
    // 暂未使用参数
    (void)users;
    (void)username;
    (void)password;
    return 0;
}

// 用户航班预订
int user_subScribe(User *users, const char *flight_number) {
    // 暂未使用参数
    (void)users;
    (void)flight_number;

    printf("订票功能尚未实现。\n");
    return 0;
}

// 用户航班取消预订
int user_del_subScribe(User *users, const char *fligh_number) {
    // 暂未使用参数
    (void)users;
    (void)fligh_number;

    printf("取消预订功能尚未实现。\n");
    return 0;
}


// 用户航班查询
int user_find_flight(User *users) {
    // 暂未使用参数
    (void)users;

    printf("查询功能尚未实现。\n");
    return 0;
}

//
