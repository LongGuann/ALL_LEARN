#include "boot_splash.h"

#define SPLASH_MIN_MS 1400U
#define SPLASH_FADE_MS 240U
#define SPLASH_TRACK_WIDTH 192
#define SPLASH_INDICATOR_WIDTH 48

static lv_obj_t *make_shape(lv_obj_t *parent, int32_t width, int32_t height,
                            int32_t radius, uint32_t color)
{
    lv_obj_t *obj = lv_obj_create(parent);
    lv_obj_remove_style_all(obj);
    lv_obj_set_size(obj, width, height);
    lv_obj_set_style_radius(obj, radius, 0);
    lv_obj_set_style_bg_color(obj, lv_color_hex(color), 0);
    lv_obj_set_style_bg_opa(obj, LV_OPA_COVER, 0);
    lv_obj_set_scrollable(obj, false);
    lv_obj_set_clickable(obj, false);
    return obj;
}

static void move_indicator(void *obj, int32_t x)
{
    lv_obj_set_x(obj, x);
}

static void fade_splash(void *obj, int32_t opacity)
{
    lv_obj_set_style_opa(obj, (lv_opa_t)opacity, 0);
}

lv_obj_t *boot_splash_show(void)
{
    /* 顶层遮罩在 UI 构建时保持有画面，并在启动期间接收触摸。 */
    lv_obj_t *splash = make_shape(lv_layer_top(), LV_PCT(100), LV_PCT(100), 0, 0x0D1726);
    lv_obj_set_clickable(splash, true);

    lv_obj_t *icon = make_shape(splash, 88, 88, 24, 0x5EEAD4);
    lv_obj_align(icon, LV_ALIGN_CENTER, 0, -61);
    lv_obj_t *tail = make_shape(icon, 12, 12, 2, 0x0D1726);
    lv_obj_align(tail, LV_ALIGN_CENTER, -11, 10);
    lv_obj_set_style_transform_rotation(tail, 450, 0);
    lv_obj_t *bubble = make_shape(icon, 46, 32, 10, 0x0D1726);
    lv_obj_align(bubble, LV_ALIGN_CENTER, 0, -3);
    for (int32_t x = -11; x <= 11; x += 11) {
        lv_obj_t *dot = make_shape(bubble, 5, 5, LV_RADIUS_CIRCLE, 0x5EEAD4);
        lv_obj_align(dot, LV_ALIGN_CENTER, x, 0);
    }

    lv_obj_t *title = lv_label_create(splash);
    lv_label_set_text(title, "RK3568 Smart IM");
    lv_obj_set_style_text_font(title, &lv_font_montserrat_28, 0);
    lv_obj_set_style_text_color(title, lv_color_hex(0xF1F5F9), 0);
    lv_obj_align(title, LV_ALIGN_CENTER, 0, 17);

    lv_obj_t *track = make_shape(splash, SPLASH_TRACK_WIDTH, 5, LV_RADIUS_CIRCLE, 0x34465A);
    lv_obj_align(track, LV_ALIGN_CENTER, 0, 64);
    lv_obj_t *indicator = make_shape(track, SPLASH_INDICATOR_WIDTH, 5, LV_RADIUS_CIRCLE, 0x5EEAD4);
    lv_obj_set_pos(indicator, 0, 0);

    lv_anim_t sweep;
    lv_anim_init(&sweep);
    lv_anim_set_var(&sweep, indicator);
    lv_anim_set_exec_cb(&sweep, move_indicator);
    lv_anim_set_values(&sweep, 0, SPLASH_TRACK_WIDTH - SPLASH_INDICATOR_WIDTH);
    lv_anim_set_duration(&sweep, 570);
    lv_anim_set_reverse_duration(&sweep, 570);
    lv_anim_set_repeat_count(&sweep, LV_ANIM_REPEAT_INFINITE);
    lv_anim_set_path_cb(&sweep, lv_anim_path_ease_in_out);
    lv_anim_start(&sweep);

    lv_refr_now(NULL);
    return splash;
}

void boot_splash_finish(lv_obj_t *splash, uint32_t elapsed_ms)
{
    lv_obj_move_foreground(splash);

    lv_anim_t fade;
    lv_anim_init(&fade);
    lv_anim_set_var(&fade, splash);
    lv_anim_set_exec_cb(&fade, fade_splash);
    lv_anim_set_values(&fade, LV_OPA_COVER, LV_OPA_TRANSP);
    lv_anim_set_duration(&fade, SPLASH_FADE_MS);
    if (elapsed_ms < SPLASH_MIN_MS) {
        lv_anim_set_delay(&fade, SPLASH_MIN_MS - elapsed_ms);
    }
    lv_anim_set_completed_cb(&fade, lv_obj_delete_anim_completed_cb);
    lv_anim_start(&fade);
}
