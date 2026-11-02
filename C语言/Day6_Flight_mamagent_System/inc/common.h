#ifndef _INC_COMMON
#define _INC_COMMON

// 提供必要的头文件支持

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <time.h>

#include "kernel_list.h"
#include "list_ext.h"

#define FLIGHT_NUMBER_CAP 20
#define CITY_CAP          64
#define USERNAME_CAP      32
#define PASSWORD_CAP      64

/* 业务头文件使用上面的容量常量，必须放在常量定义之后。 */
#include "flight.h"
#include "user.h"

#endif
