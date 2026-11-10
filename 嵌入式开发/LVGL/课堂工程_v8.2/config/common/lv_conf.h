#ifndef LV_CONF_H
#define LV_CONF_H

/* These are LVGL 8.2 options. Do not replace them with the v9.6 configuration. */
#define LV_COLOR_DEPTH APP_COLOR_DEPTH
#define LV_COLOR_16_SWAP 0
#define LV_MEM_CUSTOM 1
#define LV_MEM_CUSTOM_INCLUDE <stdlib.h>
#define LV_MEM_CUSTOM_ALLOC malloc
#define LV_MEM_CUSTOM_FREE free
#define LV_MEM_CUSTOM_REALLOC realloc

/* One monotonic clock on both platforms; no second tick thread is needed. */
#define LV_TICK_CUSTOM 1
#define LV_TICK_CUSTOM_INCLUDE "app_tick.h"
#define LV_TICK_CUSTOM_SYS_TIME_EXPR (app_tick_get_ms())

#define LV_USE_LOG 1
#define LV_LOG_PRINTF 1
#define LV_LOG_LEVEL LV_LOG_LEVEL_WARN
#define LV_USE_GPU_SDL 0
#define LV_BUILD_EXAMPLES 0
#define LV_USE_DEMO_WIDGETS 0

#endif
