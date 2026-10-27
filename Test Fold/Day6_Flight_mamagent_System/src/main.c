#include "common.h"
#include "flight.h"
#include "menu.h"

int main() {
    // 初始化航班系统
    // FlightSystem *system = initFlightSystem();
    // if (system == NULL) {
    //     printf("航班系统初始化失败。\n");
    //     return -1;
    // }

    // // 测试: 添加一些航班信息
    // DataTime dt1 = {2024, 6, 15, 10, 30};
    // Flight *flight1 = newFlight("CA123", "Beijing", "Shanghai", 500.0, 100, dt1);
    // if (flight1 != NULL) {
    //     list_add_tail(&flight1->list, &system->flights->list);
    //     system->flight_count++;
    // }

    // DataTime dt2 = {2024, 6, 16, 15, 45};
    // Flight *flight2 = newFlight("MU456", "Guangzhou", "Shenzhen", 300.0, 80, dt2);
    // if (flight2 != NULL) {
    //     list_add_tail(&flight2->list, &system->flights->list);
    //     system->flight_count++;
    // }
    // // 测试: 显示航班信息
    // displayFlightInfo(system);

    // // // 测试: 查找航班信息
    // // displayFlightInfoUser(system);

    // //flight_add(system);

    // //isplayFlightInfoUser(system);
    // // 销毁航班系统
    // // free(system);
    // flight_info_updata(system);
    // displayFlightInfo(system);

    // flight_list_destroy(system);


    /*用户登录测试*/

    User users_head = {0};
    INIT_LIST_HEAD(&users_head.list);
    INIT_LIST_HEAD(&users_head.subcribe_list);

    user_register(&users_head, "alice", "test-password");

    User *current_user = user_logIn(
        &users_head, "alice", "test-password");

    if (current_user != NULL) {
        printf("当前登录用户：%s\n", current_user->userName);
        // 后续把 current_user 传给个人订单、订票等功能
    }

    return 0;
}