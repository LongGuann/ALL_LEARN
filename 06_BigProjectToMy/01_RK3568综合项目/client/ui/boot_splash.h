#ifndef BOOT_SPLASH_H
#define BOOT_SPLASH_H

#include "lvgl.h"

/* 先绘制启动画面，再初始化字库、网络及登录视图。 */
lv_obj_t *boot_splash_show(void);
void boot_splash_finish(lv_obj_t *splash, uint32_t elapsed_ms);

#endif
