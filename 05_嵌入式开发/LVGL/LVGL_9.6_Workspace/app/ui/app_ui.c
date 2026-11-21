#include "ui/app_ui.h"
#include "components/status_card.h"
#include <stdio.h>
#include <string.h>

#if defined(APP_USE_SQUARELINE)
#include "ui.h"
void app_ui_init(void) { ui_init(); }
bool app_ui_self_test(void) { return false; }
#else
static status_card_t level_card;
static status_card_t click_card;
static lv_obj_t *slider;
static lv_obj_t *count_button;
static lv_obj_t *reset_button;
static lv_obj_t *enable_switch;
static lv_obj_t *state_label;
static unsigned clicks;

static void slider_changed(lv_event_t *event)
{
    (void)event;
    lv_label_set_text_fmt(level_card.value, "%ld %%", (long)lv_slider_get_value(slider));
}

static void count_clicked(lv_event_t *event)
{
    (void)event;
    lv_label_set_text_fmt(click_card.value, "%u", ++clicks);
}

static void switch_changed(lv_event_t *event)
{
    (void)event;
    bool enabled = lv_obj_is_checked(enable_switch);
    lv_obj_set_disabled(count_button, !enabled);
    lv_label_set_text(state_label, enabled ? "Controls enabled" : "Counter paused");
}

static void reset_clicked(lv_event_t *event)
{
    (void)event;
    clicks = 0;
    lv_label_set_text(click_card.value, "0");
    lv_slider_set_value(slider, 65, LV_ANIM_OFF);
    slider_changed(NULL);
    lv_obj_set_checked(enable_switch, true);
    switch_changed(NULL);
}

static lv_obj_t *button_create(lv_obj_t *parent, const char *text, bool primary)
{
    lv_obj_t *button = lv_button_create(parent);
    lv_obj_set_size(button, 160, 46);
    lv_obj_set_style_radius(button, 12, 0);
    lv_obj_set_style_shadow_width(button, 0, 0);
    lv_obj_set_style_bg_color(button, lv_color_hex(primary ? 0x2563EB : 0xE2E8F0), 0);
    lv_obj_set_style_text_color(button, primary ? lv_color_white() : lv_color_hex(0x0F172A), 0);
    lv_obj_t *label = lv_label_create(button);
    lv_label_set_text(label, text);
    lv_obj_center(label);
    return button;
}

void app_ui_init(void)
{
    clicks = 0;
    lv_obj_t *screen = lv_screen_active();
    lv_obj_set_style_bg_color(screen, lv_color_hex(0xF1F5F9), 0);
    lv_obj_set_style_text_color(screen, lv_color_hex(0x0F172A), 0);
    lv_obj_set_style_pad_all(screen, 28, 0);
    lv_obj_set_style_pad_row(screen, 18, 0);
    lv_obj_set_flex_flow(screen, LV_FLEX_FLOW_COLUMN);

    lv_obj_t *title = lv_label_create(screen);
    lv_label_set_text(title, "LVGL 9.6");
    lv_obj_set_style_text_font(title, &lv_font_montserrat_28, 0);
    lv_obj_t *subtitle = lv_label_create(screen);
    lv_label_set_text(subtitle, "WORK + LEARN   /   Your next interface starts here");
    lv_obj_set_width(subtitle, LV_PCT(100));
    lv_obj_set_style_text_color(subtitle, lv_color_hex(0x64748B), 0);

    lv_obj_t *cards = lv_obj_create(screen);
    lv_obj_remove_style_all(cards);
    lv_obj_set_size(cards, LV_PCT(100), LV_SIZE_CONTENT);
    lv_obj_set_flex_flow(cards, LV_FLEX_FLOW_ROW_WRAP);
    lv_obj_set_style_pad_column(cards, 16, 0);
    lv_obj_set_style_pad_row(cards, 16, 0);
    level_card = status_card_create(cards, "Target level", "65 %", "Change the slider below");
    click_card = status_card_create(cards, "Interactions", "0", "Try the counter button");
    (void)status_card_create(cards, "Library version", "9.6.0", "Pinned and ready to build");

    lv_obj_t *panel = lv_obj_create(screen);
    lv_obj_set_size(panel, LV_PCT(100), LV_SIZE_CONTENT);
    lv_obj_set_style_bg_color(panel, lv_color_white(), 0);
    lv_obj_set_style_border_color(panel, lv_color_hex(0xE2E8F0), 0);
    lv_obj_set_style_border_width(panel, 1, 0);
    lv_obj_set_style_radius(panel, 16, 0);
    lv_obj_set_style_pad_all(panel, 22, 0);
    lv_obj_set_style_pad_row(panel, 20, 0);
    lv_obj_set_flex_flow(panel, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_scrollable(panel, false);
    lv_obj_t *heading = lv_label_create(panel);
    lv_label_set_text(heading, "Explore widgets and events");
    lv_obj_set_style_text_font(heading, &lv_font_montserrat_20, 0);
    slider = lv_slider_create(panel);
    lv_obj_set_width(slider, LV_PCT(94));
    lv_obj_set_height(slider, 10);
    lv_slider_set_range(slider, 0, 100);
    lv_slider_set_value(slider, 65, LV_ANIM_OFF);
    lv_obj_add_event_cb(slider, slider_changed, LV_EVENT_VALUE_CHANGED, NULL);

    lv_obj_t *row = lv_obj_create(panel);
    lv_obj_remove_style_all(row);
    lv_obj_set_size(row, LV_PCT(100), LV_SIZE_CONTENT);
    lv_obj_set_flex_flow(row, LV_FLEX_FLOW_ROW_WRAP);
    lv_obj_set_flex_align(row, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    lv_obj_set_style_pad_column(row, 14, 0);
    lv_obj_set_style_pad_row(row, 14, 0);
    count_button = button_create(row, "Count click", true);
    lv_obj_add_event_cb(count_button, count_clicked, LV_EVENT_CLICKED, NULL);
    reset_button = button_create(row, "Reset", false);
    lv_obj_add_event_cb(reset_button, reset_clicked, LV_EVENT_CLICKED, NULL);
    enable_switch = lv_switch_create(row);
    lv_obj_set_checked(enable_switch, true);
    lv_obj_add_event_cb(enable_switch, switch_changed, LV_EVENT_VALUE_CHANGED, NULL);
    state_label = lv_label_create(row);
    lv_label_set_text(state_label, "Controls enabled");
    lv_obj_set_style_text_color(state_label, lv_color_hex(0x64748B), 0);
}

bool app_ui_self_test(void)
{
    /* Test user-visible behavior, including updates across separate widgets. */
    lv_obj_send_event(count_button, LV_EVENT_CLICKED, NULL);
    if(clicks != 1 || strcmp(lv_label_get_text(click_card.value), "1") != 0) return false;
    lv_slider_set_value(slider, 82, LV_ANIM_OFF);
    lv_obj_send_event(slider, LV_EVENT_VALUE_CHANGED, NULL);
    if(strcmp(lv_label_get_text(level_card.value), "82 %") != 0) return false;
    lv_obj_set_checked(enable_switch, false);
    lv_obj_send_event(enable_switch, LV_EVENT_VALUE_CHANGED, NULL);
    if(!lv_obj_is_disabled(count_button)) return false;
    lv_obj_send_event(reset_button, LV_EVENT_CLICKED, NULL);
    return clicks == 0 && lv_slider_get_value(slider) == 65 &&
           !lv_obj_is_disabled(count_button);
}
#endif
