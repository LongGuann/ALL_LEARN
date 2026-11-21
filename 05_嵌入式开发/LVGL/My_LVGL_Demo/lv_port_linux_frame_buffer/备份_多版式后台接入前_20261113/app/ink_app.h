#ifndef INK_APP_H
#define INK_APP_H

#include "lvgl/lvgl.h"

typedef enum {
    INK_PAGE_OVERVIEW, INK_PAGE_TASKS, INK_PAGE_ASSISTANT,
    INK_PAGE_PAPER, INK_PAGE_DEVICE, INK_PAGE_COUNT
} ink_page_t;

void ink_app_init(void);
void ink_app_show(ink_page_t page);
void ink_app_refresh(void);
ink_page_t ink_app_page(void);
/* Named controls let the headless checks exercise the same LVGL events as touch. */
lv_obj_t * ink_app_control(const char * name);
lv_obj_t * ink_app_textarea(void);

#endif
