#ifndef _INC_ADMIN
#define _INC_ADMIN

#include "common.h"
#include "flight.h"

void flight_add(FlightSystem *system);
void flight_del_add(FlightSystem *system);
void flight_info_updata(FlightSystem *system);
void flight_info_display(void);
void flight_list_destroy(FlightSystem *system);

#endif
