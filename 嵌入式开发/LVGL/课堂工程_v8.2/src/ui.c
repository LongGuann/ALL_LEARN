#include "ui.h"
#include "lvgl/lvgl.h"

static unsigned click_count;

static void button_clicked(lv_event_t *event)
{
    lv_obj_t *label = lv_event_get_user_data(event);
    lv_label_set_text_fmt(label, "Clicks: %u", ++click_count);
}

void app_ui_create(const char *platform)
{
    lv_obj_t *screen = lv_scr_act();
    lv_obj_t *title = lv_label_create(screen);
    lv_label_set_text_fmt(title, "LVGL 8.2 - %s", platform);
    lv_obj_align(title, LV_ALIGN_TOP_MID, 0, 32);

    lv_obj_t *counter = lv_label_create(screen);
    lv_label_set_text(counter, "Clicks: 0");
    lv_obj_align(counter, LV_ALIGN_CENTER, 0, -45);

    lv_obj_t *button = lv_btn_create(screen);
    lv_obj_set_size(button, 180, 60);
    lv_obj_align(button, LV_ALIGN_CENTER, 0, 30);
    lv_obj_add_event_cb(button, button_clicked, LV_EVENT_CLICKED, counter);

    lv_obj_t *label = lv_label_create(button);
    lv_label_set_text(label, "Click me");
    lv_obj_center(label);
}
