#ifndef INK_REMOTE_H
#define INK_REMOTE_H
#include "lvgl/lvgl.h"
#include <stdbool.h>
#include <stdint.h>

typedef struct {
    bool enabled, online, has_frame;
    uint32_t version, layout;
    char endpoint[160];
    char error[128];
} ink_remote_status_t;

void ink_remote_init(void);
void ink_remote_stop(void);
/* Only the LVGL thread calls poll/image/status. The worker never calls LVGL. */
bool ink_remote_poll(void);
const ink_remote_status_t * ink_remote_status(void);
const lv_img_dsc_t * ink_remote_image(void);
void ink_remote_select(unsigned layout);
void ink_remote_refresh(void);
#endif
