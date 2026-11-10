#include "app_ui.h"
#include "lvgl/lvgl.h"

/*Counter shared by the button callback and the label.*/
static uint32_t click_count;

static void on_click(lv_event_t * e)
{
    lv_obj_t * counter = lv_event_get_user_data(e);

    click_count++;
    lv_label_set_text_fmt(counter, "Clicked: %u", (unsigned)click_count);
}

/* 滑块值变化时，把值同步给进度条 */
static void on_slider_changed(lv_event_t * e)
{
    lv_obj_t * slider = lv_event_get_target(e);      /* 触发事件的对象 */
    lv_obj_t * bar    = lv_event_get_user_data(e);   /* 注册时传进来的参数 */

    lv_bar_set_value(bar, lv_slider_get_value(slider), LV_ANIM_OFF);
}

void app_ui_init(void)
{
    lv_obj_t * scr = lv_scr_act();
    lv_obj_set_style_bg_color(scr, lv_color_hex(0x0F1720), 0);

    /*A column container keeps the widgets stacked and centred.*/
    lv_obj_t * panel = lv_obj_create(scr);
    lv_obj_set_size(panel, 460, 320);
    lv_obj_center(panel);
    lv_obj_set_flex_flow(panel, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_flex_align(panel, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    lv_obj_set_style_pad_all(panel, 24, 0);
    lv_obj_set_style_pad_row(panel, 18, 0);
    lv_obj_set_style_bg_color(panel, lv_color_hex(0x1B2430), 0);
    lv_obj_set_style_border_width(panel, 0, 0);
    lv_obj_set_style_radius(panel, 12, 0);
    lv_obj_set_scrollbar_mode(panel, LV_SCROLLBAR_MODE_OFF);

    lv_obj_t * title = lv_label_create(panel);
    lv_label_set_text(title, "LVGL 8.2 Minimal Starter");
    lv_obj_set_style_text_font(title, &lv_font_montserrat_20, 0);
    lv_obj_set_style_text_color(title, lv_color_hex(0xF0F4F8), 0);

    lv_obj_t * hint = lv_label_create(panel);
    lv_label_set_text(hint, "Edit ui/app_ui.c to build your own UI");
    lv_obj_set_style_text_color(hint, lv_color_hex(0x8CA0B3), 0);

    lv_obj_t * counter = lv_label_create(panel);
    lv_label_set_text(counter, "Clicked: 0");
    lv_obj_set_style_text_color(counter, lv_color_hex(0xFF8800), 0);

    lv_obj_t * btn = lv_btn_create(panel);
    lv_obj_set_size(btn, 160, 48);
    lv_obj_add_event_cb(btn, on_click, LV_EVENT_CLICKED, counter);

    lv_obj_t * btn_label = lv_label_create(btn);
    lv_label_set_text(btn_label, "Click me ! !");
    lv_obj_center(btn_label);

        lv_obj_t * slider = lv_slider_create(panel);
    lv_obj_set_width(slider, 220);
    lv_slider_set_range(slider, 0, 100);
    lv_slider_set_value(slider, 30, LV_ANIM_OFF);

    lv_obj_t * bar = lv_bar_create(panel);
    lv_obj_set_size(bar, 220, 16);
    lv_bar_set_value(bar, 30, LV_ANIM_OFF);

    /* 注意顺序：bar 必须先创建好，才能作为 user_data 传进去 */
    lv_obj_add_event_cb(slider, on_slider_changed, LV_EVENT_VALUE_CHANGED, bar);
}
