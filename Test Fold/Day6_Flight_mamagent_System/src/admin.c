#include "admin.h"

// ---------管理员模块 ---------

// 更新输入缓冲区
void clear_input_buffer()
{
    int c;
    while ((c = getchar()) != '\n' && c != EOF)
        ;
}

// 验证时间有效性
int is_datetime(int year, int month, int day, int hour, int minute)
{
    if (year < 1900 || year > 2100)
        return 0;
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

    while(1) {  // 出发地录入
        printf("请输入航班的出发地: ");
        fgets(new_flight->departureCity, sizeof(new_flight->departureCity), stdin);
        new_flight->departureCity[strcspn(new_flight->departureCity, "\n")] = 0; // 去除换行符
        if(strlen(new_flight->departureCity) == 0) {
            printf("出发地不能为空，请重新输入。\n");
            continue;
        }
        break;
    }

    while(1) {  // 目的地录入
        printf("请输入航班的目的地: ");
        fgets(new_flight->destination, sizeof(new_flight->destination), stdin);
        new_flight->destination[strcspn(new_flight->destination, "\n")] = 0; // 去除换行符
        if(strlen(new_flight->destination) == 0) {
            printf("目的地不能为空，请重新输入。\n");
            continue;
        }
        break;
    }

    while(1) {  // 票价录入
        printf("请输入航班的票价: ");
        if(scanf("%f", &new_flight->price) != 1 || new_flight->price < 0) {
            printf("票价输入无效, 请重新输入.\n");
            while(getchar() != '\n'); // 清空输入缓冲区
            continue;
        }
        break;
    }

    while(1) {  // 座位总量录入
        printf("请输入航班的座位总量: ");
        if(scanf("%d", &new_flight->total_seats) != 1 || new_flight->total_seats <= 0) {
            printf("座位总量输入无效, 请重新输入.\n");
            while(getchar() != '\n'); // 清空输入缓冲区
            continue;
        }
        new_flight->remaining_seats = new_flight->total_seats; // 初始化
        break;
    }

    while(1) {  // 出发时间录入
        printf("请输入航班的出发时间: 年-月-日-时:分");
        if(scanf("%d %d %d %d %d", &new_flight->departure_time.year, 
                                &new_flight->departure_time.month, 
                                &new_flight->departure_time.day, 
                                &new_flight->departure_time.hour, 
                                &new_flight->departure_time.minute) != 5) {
            printf("时间输入无效, 请重新输入.\n");
            while(getchar() != '\n'); // 清空输入缓冲区
            continue;
        }
        if(is_datetime(new_flight->departure_time.year, 
                       new_flight->departure_time.month, 
                       new_flight->departure_time.day, 
                       new_flight->departure_time.hour, 
                       new_flight->departure_time.minute)) {
            break; // 时间有效，跳出循环
        }
    }

    // 初始化航班状态: 0表示正常初始化
    new_flight->flight_status = 0;

    // 初始化节点并挂载到系统链表末尾
    INIT_LIST_HEAD(&new_flight->list);
    list_add_tail(&new_flight->list, &(system->flights->list));

    // 更新航班数量
    system->flight_count++;

    printf("航班录入已完成!\n");
    printf("本次录入的航班信息为\n");
    printf("----------");
    printf("航班号 %s ", new_flight->flight_number);
    printf("----------\n");
    printf("出发地 %s -> 目的地 %s \n", new_flight->departureCity, new_flight->destination);
    printf("本航班机票价格 %f元\n", new_flight->price);
    printf("本次航班剩余 %d票\n", new_flight->total_seats);
    printf("出发时间 %d年 %d月 %d日 %d时 %d分\n", new_flight->departure_time.year,
           new_flight->departure_time.month,
           new_flight->departure_time.day,
           new_flight->departure_time.hour,
           new_flight->departure_time.minute);
    printf("-------------------------\n");
    sleep(5);
    printf("\n按任意键返回菜单...\n");
    getchar();
}

// 航班信息删除
void flight_del_add(FlightSystem *system) {
    if(system == NULL || system->flights == NULL) {
        printf("航班系统未初始化, 请联系管理员初始化航班\n");
        sleep(1);
        return;
    }
    char del_flight_number[FLIGHT_NUMBER_CAP];
    printf("请输入需要删除的航班信息: ");
    fgets(del_flight_number, sizeof(del_flight_number), stdin);
    del_flight_number[strcspn(del_flight_number, "\n")] = 0;

    // scanf("%s", del_flight_number);
    // while(getchar() != '\n');
    Flight *pos, *n;
    list_for_each_entry_safe(pos, n, &system->flights->list, list) {
        if(strcmp(pos->flight_number, del_flight_number) == 0) {
            list_del(&pos->list);
            free(pos);
            printf("航班%s删除成功\n", del_flight_number);
            return;
        }
    }
    printf("航班删除失败\n");
}

// 航班信息更新 ----> 修改航班
void flight_info_updata(FlightSystem *system) {
    if(system == NULL || system->flights == NULL) {
        printf("航班系统未初始化, 请联系管理员初始化航班\n");
        sleep(1);
        return;
    }
    char old_flight_number[FLIGHT_NUMBER_CAP];
    printf("请输入需要修改的航班信息:");
    fgets(old_flight_number, sizeof(old_flight_number), stdin);
    old_flight_number[strcspn(old_flight_number, "\n")] = 0;

    Flight *flight = findFlightByNumber(system, old_flight_number);

    if (flight == NULL) {
        printf("没有找到该航班。\n");
        return;
    }

    printf("当前航班信息：\n");
    displayFlight(flight);

    // 接下来打印修改菜单，读取 choice，执行 switch
    printf("请输入需要修改的信息\n");

    // 这里是一个临时菜单,,,后续需要打包成为一个函数放入menu中调用使用
    printf("%d, 修改航班号\n", FLIGHT_NUMBER_INFO);
    printf("%d. 修改出发地\n", FLIGHT_DEPARTURE);
    printf("%d. 修改目的地\n", FLIGHT_DESTINATION);
    printf("%d. 修改票价\n", FLIGHT_PRICE);
    printf("%d. 修改时间\n", FLIGHT_TIME);
    printf("%d. 修改座位总量\n", FLIGHT_TOTAL);
    printf("0. 返回\n");

    int choice = 0;
    scanf("%d", &choice);
    clear_input_buffer();

    switch (choice)
    {
        case FLIGHT_NUMBER_INFO :
            printf("请输入新的航班号: ");
            char updata_flight_number[FLIGHT_NUMBER_CAP];

            fgets(updata_flight_number, sizeof(updata_flight_number), stdin);
            updata_flight_number[strcspn(updata_flight_number, "\n")] = 0;

            if (updata_flight_number[0] == '\0') {
                printf("航班号不能为空。\n");
                return;
            }

            if (flight->flight_number == updata_flight_number) {
                printf("该航班号已被其他航班使用。\n");
                return;
            }
            snprintf(flight->flight_number,
                     sizeof flight->flight_number,
                     "%s", updata_flight_number);
            
            printf("航班%s修改成为%s\n", old_flight_number, flight->flight_number);
            break;
        
        case FLIGHT_DEPARTURE :
            printf("请输入新的出发地: ");
            char updata_flight_departureCity[CITY_CAP];

            fgets(updata_flight_departureCity, sizeof(updata_flight_departureCity), stdin);
            updata_flight_departureCity[strcspn(updata_flight_departureCity, "\n")] = 0;

            if(updata_flight_departureCity[0] == '\0') {
                printf("出发地不能为空\n");
                return;
            }

            if(flight->departureCity == updata_flight_departureCity) {
                printf("出发地不能与当前出发地相同\n");
                return;
            }
            // 将新的出发地写入
            snprintf(flight->departureCity,
                     sizeof flight->departureCity,
                     "%s", updata_flight_departureCity);

            printf("航班%s出发地修改为%s\n", flight->flight_number, flight->departureCity);
            break;

        case FLIGHT_DESTINATION :
            printf("请输入新的目的地: ");
            char updata_flight_destination[CITY_CAP];

            fgets(updata_flight_destination, sizeof(updata_flight_destination), stdin);
            updata_flight_destination[strcspn(updata_flight_destination, "\n")] = 0;

            if(updata_flight_destination[0] == '\0') {
                printf("目的地不能为空\n");
                return;
            }

            if(flight->destination == updata_flight_destination) {
                printf("目的地不能与当前出发地相同\n");
                return;
            }
            // 将新的目的地写入
            snprintf(flight->destination,
                     sizeof flight->destination,
                     "%s", updata_flight_destination);

            printf("航班%s目的地修改为%s\n", flight->flight_number, flight->destination);
            break;

        case FLIGHT_PRICE :
            printf("请输入新的票价: ");
            float updata_price;
            
            scanf("%f", &updata_price);
            clear_input_buffer();

            if(updata_price <= 0) {
                printf("航班票价错误\n");
                return;
            }

            if(updata_price == flight->price) {
                printf("当前票价和修改票价相同\n");
                return;
            }

            flight->price = updata_price;

            printf("航班%s票价修改为%f", flight->flight_number, flight->price);
            break;
        
        case FLIGHT_TIME :
            printf("请输入新的发机时间(年 月 日 时 分): ");
            int updata_year, updata_month, updata_day, updata_hour, updata_min;
            if(scanf("%d %d %d %d %d", &updata_year, &updata_month, &updata_day, &updata_hour, &updata_min) == 5 &&
                                       is_datetime(updata_year, updata_month, updata_day, updata_hour, updata_min)) {
                    flight->departure_time.year = updata_year;
                    flight->departure_time.month = updata_month;
                    flight->departure_time.day = updata_day;
                    flight->departure_time.hour = updata_hour;
                    flight->departure_time.minute = updata_min;
                    printf("航班%s发机时间修改为 %d-%d-%d %d:%d",  flight->flight_number,  
                                                                flight->departure_time.year,
                                                                flight->departure_time.month,
                                                                flight->departure_time.day,
                                                                flight->departure_time.hour,
                                                                flight->departure_time.minute);
                }else {
                    printf("时间错误\n");
                    return;
                }
                break;

        case FLIGHT_TOTAL :
            printf("请输入该次航班新的座位数量: ");
            int updata_total;
            if(scanf("%d", &updata_total) && updata_total > 0) {
                flight->total_seats = updata_total;
                printf("航班%s的售卖座位总量修改为%d", flight->flight_number, flight->total_seats);
            }else {
                printf("座位数错误\n");
                return;
            }
            break;
        
        case 0:
            return; // 返回主菜单
        default:
            printf("无效的选择，请重新输入。\n");

            return;
    }
}

// 航班信息显示
void flight_info_display(void) {
    printf("航班信息显示功能尚未实现\n");
}

/* ---------- 退出前释放整条链 ---------- */
void flight_list_destroy(FlightSystem *system)
{
    Flight *pos, *n;
    list_for_each_entry_safe(pos, n, &system->flights->list, list) {
        
            list_del(&pos->list);
            free(pos);
    }
    printf("航班链表释放成功\n");
}