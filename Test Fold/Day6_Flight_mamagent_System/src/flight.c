#include "flight.h"

// 航班系统

// 创建新的航班节点
Flight *newFlight(const char *flight_number,  // 航班号
                  const char *destination,    // 终点站
                  const char *departureCity,  // 始发站
                  float price,          // 价格
                  int total_seats,       // 飞机座位数量
                  DataTime departure_time// 时间 
                  )
{

    // 必须先检查空指针，才能调用 strlen()
if (flight_number == NULL ||
    destination == NULL ||
    departureCity == NULL) {
    printf("航班字符串参数不能为空指针。\n");
    return NULL;
}

if (strlen(flight_number) >= FLIGHT_NUMBER_CAP ||
    strlen(destination) >= CITY_CAP ||
    strlen(departureCity) >= CITY_CAP) {
    printf("航班号或城市名称过长。\n");
    return NULL;
}

    Flight *flight_node = malloc(sizeof(Flight));
    if(flight_node == NULL) {
        printf("newFlightNode create is failed\n");
        return NULL;
    }
    // 向新航班写入数据
snprintf(flight_node->flight_number,
         sizeof flight_node->flight_number,
         "%s", flight_number);

snprintf(flight_node->destination,
         sizeof flight_node->destination,
         "%s", destination);

snprintf(flight_node->departureCity,
         sizeof flight_node->departureCity,
         "%s", departureCity);

    flight_node->price = price;
    flight_node->total_seats = total_seats;
    flight_node->remaining_seats = total_seats;
    flight_node->flight_status = 0;
    flight_node->departure_time = departure_time;

    return flight_node;
}

// 枚举结构体 用来表示选择航班的查询条件
enum FLIGHTINFO {
    FLIGHT_NUMBER_INFO = 1,   // 航班号
    FLIGHT_DEPARTURE,    // 出发地
    FLIGHT_DESTINATION,   // 目的地
    FLIGHT_PRICE,        // 票价
    FLIGHT_TIME,         // 时间
    FLIGHT_ALL,          // 全部
};

// 初始化航班系统
FlightSystem *initFlightSystem() {
    DataTime default_time = {};
    Flight *Head = newFlight("", "", "", 0.0, 0, default_time);  // 链表头节点
    INIT_LIST_HEAD(&Head->list);  // 初始化链表头节点

    FlightSystem *system = malloc(sizeof(FlightSystem));
    if(system == NULL) {
        printf("initFlightSystem create is failed\n");
        return NULL;
    }

    system->flight_count = 0;
    system->flights = Head;
    return system;
}

// 航班查询
void displayFlightInfo(FlightSystem *system) {
    // system("clear");

    if(system->flight_count == 0) {
        printf("当前没有航班信息！\n");
        sleep(2);
        return;
    }

    struct list_head *head = &system->flights->list;
    Flight *flight_node;
    list_for_each_entry(flight_node, head, list) {
        printf("航班号: %s | 出发地: %s | 目的地: %s | 票价: %.2f | 剩余座位: %d | 总座位: %d | 航班状态: %d | 出发时间: %04d-%02d-%02d %02d:%02d\n",
               flight_node->flight_number,
               flight_node->departureCity,
               flight_node->destination,
               flight_node->price,
               flight_node->remaining_seats,
               flight_node->total_seats,
               flight_node->flight_status,
               flight_node->departure_time.year,
               flight_node->departure_time.month,
               flight_node->departure_time.day,
               flight_node->departure_time.hour,
               flight_node->departure_time.minture);
    }

    printf("\n按任意键返回主菜单...\n");
    getchar(); // 等待用户输入
    getchar(); // 再次等待用户输入，确保按键被捕获
    return;
}

// 航班查询 ---> 航班号
Flight *findFlightByNumber(FlightSystem *system, const char *flight_number) {
    struct list_head *head = &system->flights->list;
    Flight *flight_node;
    list_for_each_entry(flight_node, head, list) {
        if(strcmp(flight_node->flight_number, flight_number) == 0) {
            return flight_node; // 找到航班，返回指针
        }
    }
    return NULL; // 未找到航班，返回NULL
}

// 航班查询 ---> 接受各类查询方式返回的航班节点,然后打印航班信息
void displayFlight(Flight *flight_node) {
    if(flight_node == NULL) {
        printf("未找到航班信息！\n");
        return;
    }

    printf("航班号: %s | 出发地: %s | 目的地: %s | 票价: %.2f | 剩余座位: %d | 总座位: %d | 航班状态: %d | 出发时间: %04d-%02d-%02d %02d:%02d\n",
           flight_node->flight_number,
           flight_node->departureCity,
           flight_node->destination,
           flight_node->price,
           flight_node->remaining_seats,
           flight_node->total_seats,
           flight_node->flight_status,
           flight_node->departure_time.year,
           flight_node->departure_time.month,
           flight_node->departure_time.day,
           flight_node->departure_time.hour,
           flight_node->departure_time.minture);
}

// 航班查询 ---> 出发地
Flight *findFlightByDeparture(FlightSystem *system, const char *departureCity) {
    struct list_head *head = &system->flights->list;
    Flight *flight_node;
    list_for_each_entry(flight_node, head, list) {
        if(strcmp(flight_node->departureCity, departureCity) == 0) {
            return flight_node; // 找到航班，返回指针
        }
    }
    return NULL; // 未找到航班，返回NULL
}

// 航班查询 ---> 目的地
Flight *findFlightByDestination(FlightSystem *system, const char *destination) {
    struct list_head *head = &system->flights->list;
    Flight *flight_node;
    list_for_each_entry(flight_node, head, list) {
        if(strcmp(flight_node->destination, destination) == 0) {    
            return flight_node; // 找到航班，返回指针
        }
    }
    return NULL; // 未找到航班，返回NULL
}  

// 航班查询 ---> 票价(浮动票价)
Flight *findFlightByPrice(FlightSystem *system, float price) {
    struct list_head *head = &system->flights->list;
    Flight *flight_node;
    float lower_bound = price * 0.9; // 票价下限
    float upper_bound = price * 1.1; // 票价上限
    list_for_each_entry(flight_node, head, list) {
        if(flight_node->price >= lower_bound && flight_node->price <= upper_bound) {
            return flight_node; // 找到航班，返回指针
        }
    }
    return NULL; // 未找到航班，返回NULL
}

// 航班查询 ---> 时间
Flight *findFlightByTime(FlightSystem *system, DataTime departure_time) {
    struct list_head *head = &system->flights->list;
    Flight *flight_node;
    list_for_each_entry(flight_node, head, list) {
        if(flight_node->departure_time.year == departure_time.year    &&
            flight_node->departure_time.month == departure_time.month &&
            flight_node->departure_time.day == departure_time.day     &&
            flight_node->departure_time.hour == departure_time.hour   &&
            flight_node->departure_time.minture == departure_time.minture) {
                return flight_node;
            }
    }
    return NULL;
}

// 航班查询 ---> 汇总版本
void displayFlightInfoUser(FlightSystem *system) {

    int choice = 0;

    while(1) {
        // system("clear");
        printf("\n=====航班查询系统=====\n");
        printf("1. 按航班号查询\n");
        printf("2. 按出发地查询\n");
        printf("3. 按目的地查询\n");
        printf("4. 按票价查询\n");
        printf("5. 按时间查询\n");
        printf("6. 显示所有航班信息\n");
        printf("0. 返回主菜单\n");
        printf("请选择查询方式: ");
        
        if(scanf("%d", &choice) != 1) {
            printf("输入无效, 返回上一级菜单。\n");
            return;
        }
        getchar(); // 清除输入缓冲区中的换行符


        switch(choice) {
            case FLIGHT_NUMBER_INFO: {
                char flight_number[FLIGHT_NUMBER_CAP];
                printf("请输入航班号: ");
                scanf("%s", flight_number);
                Flight *flight_node = findFlightByNumber(system, flight_number);
                displayFlight(flight_node);
                break;
            }
            case FLIGHT_DEPARTURE: {
                char departureCity[CITY_CAP];
                printf("请输入出发地: ");
                scanf("%s", departureCity);
                Flight *flight_node = findFlightByDeparture(system, departureCity);
                displayFlight(flight_node);
                break;
            }
            case FLIGHT_DESTINATION: {
                char destination[CITY_CAP];
                printf("请输入目的地: ");
                scanf("%s", destination);
                Flight *flight_node = findFlightByDestination(system, destination);
                displayFlight(flight_node);
                break;
            }
            case FLIGHT_PRICE: {
                float price;
                printf("请输入票价: ");
                scanf("%f", &price);
                Flight *flight_node = findFlightByPrice(system, price);
                displayFlight(flight_node);
                break;
            }
            case FLIGHT_TIME: {
                DataTime departure_time;
                printf("请输入出发时间 (格式: YYYY MM DD HH mm): ");
                scanf("%d %d %d %d %d", &departure_time.year, &departure_time.month, &departure_time.day, &departure_time.hour, &departure_time.minture);
                Flight *flight_node = findFlightByTime(system, departure_time);
                displayFlight(flight_node);
                break;
            }
            case FLIGHT_ALL:
                displayFlightInfo(system);
                break;
            case 0:
                return; // 返回主菜单
            default:
                printf("无效的选择，请重新输入。\n");
        }
    }
}

// 航班预订 ---> 用户预订航班
void user_flight_subscribe(FlightSystem *system) {
    // system("clear");
    char flight_number[FLIGHT_NUMBER_CAP];
    while(1) {
        printf("请输入要预订的航班号 (输入 'exit' 退出菜单) : ");
        fgets(flight_number, sizeof(flight_number), stdin);
        flight_number[strcspn(flight_number, "\n")] = 0; // 去除换行符
        if(strcmp(flight_number, "exit") == 0) {
            break;
        }
        struct list_head *head = &(system->flights->list);
        Flight *flight_node;
        list_for_each_entry(flight_node, head, list) {
            if(strcmp(flight_node->flight_number, flight_number) == 0) {
                if(flight_node->remaining_seats > 0) {
                    flight_node->remaining_seats--;
                    printf("预订成功！当前预订航班号为: %s, 剩余座位: %d\n", flight_node->flight_number , flight_node->remaining_seats);
                } else {
                    printf("预订失败，航班已满！\n");
                }
                break;
            }
        }
    }
}


// 用户取消预订航班
void user_flight_cancel(FlightSystem *system) {
    char flight_number[FLIGHT_NUMBER_CAP];
    while(1) {
        printf("请输入要取消预订的航班号: (输入 'exit' 退出菜单) : ");
        fgets(flight_number, sizeof(flight_number), stdin);
        flight_number[strcspn(flight_number, "\n")] = 0;
        if(strcmp(flight_number, "exit") == 0) {
            break;
        }
        struct list_head *head = &(system->flights->list);
        Flight *flight_node;
        list_for_each_entry(flight_node, head, list) {
            if(strcmp(flight_node->flight_number, flight_number) == 0) {
                flight_node->remaining_seats++;
                printf("取消预订成功! 已经取消航班号: %s, 剩余座位: %d\n", flight_node->flight_number, flight_node->remaining_seats);
                break;
            }
        }
    }
}

// 用户查看已预订航班 --- 可以查看所有已预订航班信息 -- 无需手动输入航班号 - 直接查找用户表检索预订航班
void user_flight_view(FlightSystem *system) {
    char flight_number[FLIGHT_NUMBER_CAP];
    while(1) {
        printf("请输入要查看的航班号: (输入 'exit' 退出菜单) : ");
        fgets(flight_number, sizeof(flight_number), stdin);
        flight_number[strcspn(flight_number, "\n")] = 0;
        if(strcmp(flight_number, "exit") == 0) {
            break;
        }
        struct list_head *head = &(system->flights->list);
        Flight *flight_node;
        list_for_each_entry(flight_node, head, list) {
            if(strcmp(flight_node->flight_number, flight_number) == 0) {
                displayFlight(flight_node);
                break;
            }
        }
    }
}

// 航班数据
void moco_data(FlightSystem *system) {
    DataTime time1 = {2026, 10, 26, 10, 30};
    Flight *flight1 = newFlight("CA123", "Beijing", "Shanghai", 500.0, 100, time1);
    list_add_tail(&flight1->list, &system->flights->list);
    system->flight_count++;

    DataTime time2 = {2026, 10, 16, 14, 45};
    Flight *flight2 = newFlight("MU456", "Guangzhou", "Shenzhen", 300.0, 80, time2);
    list_add_tail(&flight2->list, &system->flights->list);
    system->flight_count++;

    DataTime time3 = {2026, 10, 17, 9, 15};
    Flight *flight3 = newFlight("CZ789", "Chengdu", "Xi'an", 400.0, 120, time3);
    list_add_tail(&flight3->list, &system->flights->list);
    system->flight_count++;
}