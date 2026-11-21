#ifndef APP_PORT_H
#define APP_PORT_H
#include "lvgl.h"
#include <stdbool.h>
#include <stdint.h>

/* Display and input initialization lives here, independently of the UI. */
bool app_port_init(int width, int height);
void app_port_deinit(void);
const char *app_port_name(void);
uint32_t app_port_millis(void);
void app_port_sleep(uint32_t ms);
unsigned app_port_frame_count(void);
bool app_port_write_ppm(const char *path);
#endif
