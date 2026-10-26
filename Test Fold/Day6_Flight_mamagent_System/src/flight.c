#include "flight.h"

// 航班系统

// 创建新的航班节点
Flight *newFlight(char *flight_number,  // 航班号
                  char *destination,    // 终点站
                  char *departureCity,  // 始发站
                  float price,          // 价格
                  int total_seats,       // 飞机座位数量
                  DataTime departure_time// 时间 
                  )
{
    Flight *flight_node = malloc(sizeof(Flight));
    if(flight_node == NULL) {
        printf("newFlightNode create is failed\n");
        return NULL;
    }

    // 向新航班写入数据
    strncpy(flight_node->flight_number, flight_number, sizeof(flight_node->flight_number));
    strncpy(flight_node->destination, destination, sizeof(flight_node->destination));
    strncpy(flight_node->departureCity, departureCity, sizeof(flight_node->departureCity));

    flight_node->price = price;
    flight_node->total_seats = total_seats;
    flight_node->remaining_seats = total_seats;
    flight_node->flight_status = 0;
    flight_node->departure_time = departure_time;

    return flight_node;
}


