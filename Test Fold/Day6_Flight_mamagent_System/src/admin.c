#include "admin.h"

// ---------管理员模块 ---------

// 验证时间有效性
static int is_datetime(int year, int month, int day, int hour, int minute)
{
    if (month < 1 || month > 12)
        return 0;
    if (day < 1 || day > 31)
        return 0; // 简化验证
    if (hour < 0 || hour > 23)
        return 0;
    if (minute < 0 || minute > 59)
        return 0;
    return 1;
}

// 航班信息录入
void flight_add(FlightSystem *system) {
    if(system == NULL || system->flights == NULL) {
        printf("航班系统未初始化, 请联系管理员初始化航班\n");
        sleep(1);
        return;
    }

    //system("clear");
    printf("--------------------\n");
    printf("请输入航班的录入信息\n");
    printf("--------------------\n");

    Flight *new_flight = malloc(sizeof(Flight));
    if(new_flight == NULL) {
        perror("new_flight malloc failed");
        return;
    }

    while(1) {  // 航班号录入
        printf("请输入需要录入的航班号: ");
        fgets(new_flight->flight_number, sizeof(new_flight->flight_number), stdin);
        new_flight->flight_number[strcspn(new_flight->flight_number, "\n")] = 0; // 去除换行符
        if(strlen(new_flight->flight_number) == 0) {
            printf("航班号不能为空，请重新输入。\n");
            continue;
        }
        if(findFlightByNumber(system, new_flight->flight_number) != NULL) {
            printf("航班号%s已存在, 请重新输入。\n", new_flight->flight_number);
            continue;
        }
        break;
    }


}

// 航班信息取消
void flight_del_add(void) {
    printf("航班取消功能尚未实现\n");
}

// 航班信息更新
void flight_info_updata(void) {
    printf("航班更新功能尚未实现\n");
}

// 航班信息显示
void flight_info_display(void) {
    printf("航班信息显示功能尚未实现\n");
}
