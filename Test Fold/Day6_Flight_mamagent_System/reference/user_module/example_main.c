#include "user.h"

/* 固定未来时间方便反复测试；业务时间按进程本地时区解释。 */
int main(void)
{
    User users_head = {0};
    user_list_init(&users_head);
    User *current_user = NULL;

    /* 头节点由当前作用域持有，实际航班节点在堆上。 */
    Flight flight_head = {0};
    INIT_LIST_HEAD(&flight_head.list);
    FlightSystem system = {&flight_head, 0};
    DataTime future = {2099, 11, 1, 10, 30};
    Flight *flight = newFlight("CA123", "Beijing", "Shanghai", 500.0f, 2, future);
    if (flight == NULL)
        return EXIT_FAILURE;
    list_add_tail(&flight->list, &flight_head.list);
    system.flight_count++;

    int result = EXIT_FAILURE;
    if (!user_register(&users_head, "alice", "test-password"))
        goto cleanup;
    current_user = user_logIn(&users_head, "alice", "test-password");
    if (current_user == NULL)
        goto cleanup;
    printf("登录成功：%s\n", current_user->userName);

    if (!user_subScribe(&system, current_user, "CA123"))
        goto cleanup;
    puts("订票后查看个人订单：");
    user_find_flight(&system, current_user);

    puts("有有效预订时尝试注销，预期被拒绝：");
    if (user_del(&users_head, &current_user, "test-password"))
        goto cleanup;

    if (!user_del_subScribe(&system, current_user, "CA123"))
        goto cleanup;
    puts("退订后，保留已取消记录：");
    user_find_flight(&system, current_user);

    if (!user_logOut(&current_user))
        goto cleanup;
    current_user = user_logIn(&users_head, "alice", "test-password");
    if (current_user == NULL)
        goto cleanup;
    puts("退出后可以再次登录。");

    if (!user_del(&users_head, &current_user, "test-password"))
        goto cleanup;
    if (user_logIn(&users_head, "alice", "test-password") != NULL)
        goto cleanup;
    puts("注销成功：当前登录指针为空，账号已无法登录。");
    result = EXIT_SUCCESS;

cleanup:
    /* 整个程序退出：先释放用户和订单，再释放航班。 */
    user_list_destroy(&users_head, &current_user);
    list_del(&flight->list);
    free(flight);
    system.flight_count = 0;
    return result;
}
