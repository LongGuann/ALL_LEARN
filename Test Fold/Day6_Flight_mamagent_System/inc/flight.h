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
    int minute;
}DataTime;

// 航班信息 --: 包含航班的详细信息
typedef struct Flight {
    char flight_number[FLIGHT_NUMBER_CAP];    // 航班号
    char destination[CITY_CAP];      // 目的地
    char departureCity[CITY_CAP];    // 出发地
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
Flight *newFlight(const char *flight_number,  // 航班号
                  const char *destination,    // 终点站
                  const char *departureCity,  // 始发站
                  float price,          // 价格
                  int total_seats,       // 飞机座位数量
                  DataTime departure_time// 时间 
                  );

// 枚举结构体 用来表示选择航班的查询条件
enum FLIGHTINFO {
    FLIGHT_NUMBER_INFO = 1,   // 航班号
    FLIGHT_DEPARTURE,    // 出发地
    FLIGHT_DESTINATION,   // 目的地
    FLIGHT_PRICE,        // 票价
    FLIGHT_TIME,         // 时间
    FLIGHT_TOTAL,       // 航班座位数量
    FLIGHT_ALL,          // 全部
};

// 初始化航班系统
FlightSystem *initFlightSystem();

// 航班查询
void displayFlightInfo(FlightSystem *system);

// 航班查询 ---> 航班号
Flight *findFlightByNumber(FlightSystem *system, const char *flight_number);

// 航班查询 ---> 接受各类查询方式返回的航班节点,然后打印航班信息
void displayFlight(Flight *flight_node);

// 航班查询 ---> 出发地
Flight *findFlightByDeparture(FlightSystem *system, const char *departureCity);

// 航班查询 ---> 目的地
Flight *findFlightByDestination(FlightSystem *system, const char *destination);

// 航班查询 ---> 票价(浮动票价)
Flight *findFlightByPrice(FlightSystem *system, float price);

// 航班查询 ---> 时间
Flight *findFlightByTime(FlightSystem *system, DataTime departure_time);

// 航班查询 ---> 汇总版本
void displayFlightInfoUser(FlightSystem *system);

// 航班预订 ---> 用户预订航班
void user_flight_subscribe(FlightSystem *system);

// 用户取消预订航班
void user_flight_cancel(FlightSystem *system);

// 用户查看已预订航班
void user_flight_view(FlightSystem *system);

// 航班数据
void moco_data(FlightSystem *system);

#endif