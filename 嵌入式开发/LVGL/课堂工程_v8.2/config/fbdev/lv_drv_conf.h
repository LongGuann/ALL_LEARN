#ifndef LV_DRV_CONF_H
#define LV_DRV_CONF_H

#include "lv_conf.h"

#define USE_SDL 0
#define USE_FBDEV 1
#define USE_EVDEV APP_ENABLE_EVDEV
#define USE_XKB 0
#define FBDEV_PATH APP_FBDEV_PATH
#define EVDEV_NAME APP_INPUT_DEVICE

/* Set calibration only after measuring the touchscreen's actual axis ranges. */
#define EVDEV_SWAP_AXES 0
#define EVDEV_CALIBRATE 0
#define EVDEV_HOR_MIN 0
#define EVDEV_HOR_MAX 4095
#define EVDEV_VER_MIN 0
#define EVDEV_VER_MAX 4095

#endif
