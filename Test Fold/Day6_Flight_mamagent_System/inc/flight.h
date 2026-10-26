#ifndef _INC_FLIGHT
#define _INC_FLIGHT

// 提供航班系统的必要头文件支持
#include "common.h"

// 航班信息时间戳
typedef struct DataTime {
    int year;
    int month;
    int day;
    int hour;
    int minture;
}DataTime;

// 航班信息 --: 包含航班的详细信息
typedef struct Flight {
    char *flight_number;    // 航班号
    char *destination;      // 目的地
    char *departureCity;    // 出发地
    float price;            // 票价
    int remaining_seats;    // 剩余座位
    int total_seats;        // 座位总量
    int flight_status;      // 航班信息标志位 0--->正常 | 1-->延误 | 2--->取消
    DataTime departure_time;// 航班出发时间
    struct list_head list;  // 链表关系指针 
}Flight;

// 航班管理结构体
typedef struct FlightSystem {
    Flight *flights;    // 大结构体的头节点
    int flight_count;    // 当日航班数量
}FlightSystem;

// 创建一个新的航班节点函数

#endif