#ifndef STATUS_CARD_H
#define STATUS_CARD_H
#include "lvgl.h"
typedef struct {
    lv_obj_t *root;
    lv_obj_t *value;
} status_card_t;

/* A small reusable native LVGL component; independent of SquareLine. */
status_card_t status_card_create(lv_obj_t *parent, const char *title,
                                 const char *value, const char *detail);
#endif
