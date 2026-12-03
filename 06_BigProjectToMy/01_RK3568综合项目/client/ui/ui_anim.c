/**
 * @file    ui_anim.c
 * @brief   客户端统一界面过渡动画引擎实现
 * @details 通过 LVGL 样式变换属性（translate_x / translate_y / opa）驱动过渡动画，
 *          避免破坏 Flex 与 Align 布局约束；所有入口均先取消旧动画，彻底杜绝快速切换时的竞态隐藏缺陷。
 */

#include "ui_anim.h"

/* ---------------- 动画执行回调 ---------------- */

static void exec_translate_x(void *var, int32_t v)
{
    lv_obj_set_style_translate_x((lv_obj_t *)var, v, 0);
}

static void exec_translate_y(void *var, int32_t v)
{
    lv_obj_set_style_translate_y((lv_obj_t *)var, v, 0);
}

static void exec_opa(void *var, int32_t v)
{
    if (v < 0) v = 0;
    if (v > 255) v = 255;
    lv_obj_set_style_opa((lv_obj_t *)var, (lv_opa_t)v, 0);
}

static void on_enter_completed(lv_anim_t *a)
{
    lv_obj_t *obj = (lv_obj_t *)a->var;
    if (!obj || !lv_obj_is_valid(obj)) return;
    lv_obj_set_style_translate_x(obj, 0, 0);
    lv_obj_set_style_translate_y(obj, 0, 0);
    lv_obj_set_style_opa(obj, LV_OPA_COVER, 0);
}

static void on_hide_completed(lv_anim_t *a)
{
    lv_obj_t *obj = (lv_obj_t *)a->var;
    ui_anim_done_cb_t cb = (ui_anim_done_cb_t)lv_anim_get_user_data(a);
    if (obj && lv_obj_is_valid(obj)) {
        lv_obj_set_hidden(obj, true);
        lv_obj_set_style_translate_x(obj, 0, 0);
        lv_obj_set_style_translate_y(obj, 0, 0);
        lv_obj_set_style_opa(obj, LV_OPA_COVER, 0);
    }
    if (cb) cb();
}

static void on_toast_out_completed(lv_anim_t *a)
{
    lv_obj_t *toast = (lv_obj_t *)a->var;
    if (toast && lv_obj_is_valid(toast)) {
        lv_obj_delete_async(toast);
    }
}

/* ---------------- 内部辅助：启动单属性动画 ---------------- */

static void start_prop_anim(lv_obj_t *obj, lv_anim_exec_xcb_t exec_cb,
                            int32_t start_v, int32_t end_v, uint32_t dur_ms,
                            uint32_t delay_ms, lv_anim_path_cb_t path_cb,
                            lv_anim_completed_cb_t done_cb, void *user_data);

static void on_toast_in_completed(lv_anim_t *a)
{
    lv_obj_t *toast = (lv_obj_t *)a->var;
    uint32_t hold_ms = (uint32_t)(uintptr_t)lv_anim_get_user_data(a);
    if (!toast || !lv_obj_is_valid(toast)) return;

    lv_obj_set_style_translate_y(toast, 0, 0);
    lv_obj_set_style_opa(toast, LV_OPA_COVER, 0);

    /* 2. 入场结束后再派发带延时的退场淡出与微沉动画，避免同属性动画相互覆盖 */
    start_prop_anim(toast, exec_translate_y, 0, 16, 220, hold_ms,
                    lv_anim_path_ease_in, NULL, NULL);
    start_prop_anim(toast, exec_opa, LV_OPA_COVER, LV_OPA_TRANSP, 220, hold_ms,
                    lv_anim_path_ease_in, on_toast_out_completed, NULL);
}

static void start_prop_anim(lv_obj_t *obj, lv_anim_exec_xcb_t exec_cb,
                            int32_t start_v, int32_t end_v, uint32_t dur_ms,
                            uint32_t delay_ms, lv_anim_path_cb_t path_cb,
                            lv_anim_completed_cb_t done_cb, void *user_data)
{
    lv_anim_t a;
    lv_anim_init(&a);
    lv_anim_set_var(&a, obj);
    lv_anim_set_exec_cb(&a, exec_cb);
    lv_anim_set_values(&a, start_v, end_v);
    lv_anim_set_duration(&a, dur_ms);
    if (delay_ms > 0) lv_anim_set_delay(&a, delay_ms);
    lv_anim_set_path_cb(&a, path_cb);
    if (done_cb) {
        lv_anim_set_completed_cb(&a, done_cb);
        lv_anim_set_user_data(&a, user_data);
    }
    lv_anim_start(&a);
}

/* ---------------- 对外接口实现 ---------------- */

void ui_anim_cancel(lv_obj_t *obj)
{
    if (!obj || !lv_obj_is_valid(obj)) return;
    lv_anim_delete(obj, exec_translate_x);
    lv_anim_delete(obj, exec_translate_y);
    lv_anim_delete(obj, exec_opa);
    lv_obj_set_style_translate_x(obj, 0, 0);
    lv_obj_set_style_translate_y(obj, 0, 0);
    lv_obj_set_style_opa(obj, LV_OPA_COVER, 0);
}

void ui_anim_enter(lv_obj_t *obj, int32_t from_dx, int32_t from_dy, uint32_t dur_ms)
{
    if (!obj || !lv_obj_is_valid(obj)) return;
    ui_anim_cancel(obj);
    lv_obj_set_hidden(obj, false);

    if (dur_ms == 0) return;

    lv_obj_set_style_opa(obj, LV_OPA_20, 0);
    start_prop_anim(obj, exec_opa, LV_OPA_20, LV_OPA_COVER, dur_ms, 0,
                    lv_anim_path_ease_out, on_enter_completed, NULL);

    if (from_dx != 0) {
        lv_obj_set_style_translate_x(obj, from_dx, 0);
        start_prop_anim(obj, exec_translate_x, from_dx, 0, dur_ms, 0,
                        lv_anim_path_ease_out, NULL, NULL);
    }
    if (from_dy != 0) {
        lv_obj_set_style_translate_y(obj, from_dy, 0);
        start_prop_anim(obj, exec_translate_y, from_dy, 0, dur_ms, 0,
                        lv_anim_path_ease_out, NULL, NULL);
    }
}

void ui_anim_leave_hide(lv_obj_t *obj, int32_t to_dx, int32_t to_dy,
                        uint32_t dur_ms, ui_anim_done_cb_t on_done)
{
    if (!obj || !lv_obj_is_valid(obj)) {
        if (on_done) on_done();
        return;
    }
    if (lv_obj_is_hidden(obj) || dur_ms == 0) {
        ui_anim_cancel(obj);
        lv_obj_set_hidden(obj, true);
        if (on_done) on_done();
        return;
    }

    lv_anim_delete(obj, exec_translate_x);
    lv_anim_delete(obj, exec_translate_y);
    lv_anim_delete(obj, exec_opa);

    int32_t cur_opa = (int32_t)lv_obj_get_style_opa(obj, 0);
    int32_t cur_x   = lv_obj_get_style_translate_x(obj, 0);
    int32_t cur_y   = lv_obj_get_style_translate_y(obj, 0);

    start_prop_anim(obj, exec_opa, cur_opa, LV_OPA_TRANSP, dur_ms, 0,
                    lv_anim_path_ease_in, on_hide_completed, (void *)on_done);

    if (to_dx != 0 || cur_x != 0) {
        start_prop_anim(obj, exec_translate_x, cur_x, to_dx, dur_ms, 0,
                        lv_anim_path_ease_in, NULL, NULL);
    }
    if (to_dy != 0 || cur_y != 0) {
        start_prop_anim(obj, exec_translate_y, cur_y, to_dy, dur_ms, 0,
                        lv_anim_path_ease_in, NULL, NULL);
    }
}

void ui_anim_slide_show(lv_obj_t *obj, int32_t from_dx, int32_t from_dy, uint32_t dur_ms)
{
    if (!obj || !lv_obj_is_valid(obj)) return;
    ui_anim_cancel(obj);
    lv_obj_set_hidden(obj, false);

    if (dur_ms == 0) return;

    if (from_dx != 0) {
        lv_obj_set_style_translate_x(obj, from_dx, 0);
        start_prop_anim(obj, exec_translate_x, from_dx, 0, dur_ms, 0,
                        lv_anim_path_ease_out, on_enter_completed, NULL);
    }
    if (from_dy != 0) {
        lv_obj_set_style_translate_y(obj, from_dy, 0);
        start_prop_anim(obj, exec_translate_y, from_dy, 0, dur_ms, 0,
                        lv_anim_path_ease_out,
                        (from_dx == 0) ? on_enter_completed : NULL, NULL);
    }
}

void ui_anim_slide_hide(lv_obj_t *obj, int32_t to_dx, int32_t to_dy,
                        uint32_t dur_ms, ui_anim_done_cb_t on_done)
{
    if (!obj || !lv_obj_is_valid(obj)) {
        if (on_done) on_done();
        return;
    }
    if (lv_obj_is_hidden(obj) || dur_ms == 0 || (to_dx == 0 && to_dy == 0)) {
        ui_anim_cancel(obj);
        lv_obj_set_hidden(obj, true);
        if (on_done) on_done();
        return;
    }

    lv_anim_delete(obj, exec_translate_x);
    lv_anim_delete(obj, exec_translate_y);
    lv_anim_delete(obj, exec_opa);

    int32_t cur_x = lv_obj_get_style_translate_x(obj, 0);
    int32_t cur_y = lv_obj_get_style_translate_y(obj, 0);

    if (to_dx != 0) {
        start_prop_anim(obj, exec_translate_x, cur_x, to_dx, dur_ms, 0,
                        lv_anim_path_ease_in, on_hide_completed, (void *)on_done);
    }
    if (to_dy != 0) {
        start_prop_anim(obj, exec_translate_y, cur_y, to_dy, dur_ms, 0,
                        lv_anim_path_ease_in,
                        (to_dx == 0) ? on_hide_completed : NULL,
                        (to_dx == 0) ? (void *)on_done : NULL);
    }
}

static void on_switch_pane_completed(lv_anim_t *a)
{
    lv_obj_t *new_pane = (lv_obj_t *)a->var;
    lv_obj_t *old_pane = (lv_obj_t *)lv_anim_get_user_data(a);
    if (new_pane && lv_obj_is_valid(new_pane)) {
        lv_obj_set_style_translate_x(new_pane, 0, 0);
        lv_obj_set_style_translate_y(new_pane, 0, 0);
        lv_obj_set_style_opa(new_pane, LV_OPA_COVER, 0);
    }
    if (old_pane && old_pane != new_pane && lv_obj_is_valid(old_pane)) {
        lv_obj_set_hidden(old_pane, true);
        lv_obj_set_style_translate_x(old_pane, 0, 0);
        lv_obj_set_style_translate_y(old_pane, 0, 0);
        lv_obj_set_style_opa(old_pane, LV_OPA_COVER, 0);
    }
}

void ui_anim_switch_pane(lv_obj_t *old_pane, lv_obj_t *new_pane,
                         int32_t from_dx, int32_t from_dy, uint32_t dur_ms)
{
    if (!new_pane || !lv_obj_is_valid(new_pane)) return;
    if (old_pane == new_pane && !lv_obj_is_hidden(new_pane)) return;

    lv_obj_t *parent = lv_obj_get_parent(new_pane);
    bool has_outgoing = old_pane && old_pane != new_pane &&
                        lv_obj_is_valid(old_pane) && !lv_obj_is_hidden(old_pane);

    /* 保持新面板完全不透明 (LV_OPA_COVER) 执行纯位移滑入，启用 LVGL 不透明覆盖裁剪，
     * 避免同时对两张 940x560 带阴影大面板执行软件 Alpha 混合导致的掉帧卡顿。 */
    ui_anim_cancel(new_pane);
    lv_obj_set_hidden(new_pane, false);
    lv_obj_move_foreground(new_pane);

    if (has_outgoing) {
        ui_anim_cancel(old_pane);
    }

    if (dur_ms == 0 || (from_dx == 0 && from_dy == 0)) {
        if (has_outgoing) lv_obj_set_hidden(old_pane, true);
        return;
    }

    lv_obj_t *hide_target = has_outgoing ? old_pane : NULL;
    if (from_dx != 0) {
        lv_obj_set_style_translate_x(new_pane, from_dx, 0);
        start_prop_anim(new_pane, exec_translate_x, from_dx, 0, dur_ms, 0,
                        lv_anim_path_ease_out, on_switch_pane_completed, hide_target);
    }
    if (from_dy != 0) {
        lv_obj_set_style_translate_y(new_pane, from_dy, 0);
        start_prop_anim(new_pane, exec_translate_y, from_dy, 0, dur_ms, 0,
                        lv_anim_path_ease_out,
                        (from_dx == 0) ? on_switch_pane_completed : NULL,
                        (from_dx == 0) ? hide_target : NULL);
    }

    if (has_outgoing && parent && dur_ms > 0) {
        /* 遮住切换中的内容区，避免误触仍在垫底的旧面板。 */
        lv_obj_t *shield = lv_obj_create(parent);
        lv_obj_remove_style_all(shield);
        lv_obj_set_size(shield, LV_PCT(100), LV_PCT(100));
        lv_obj_set_clickable(shield, true);
        lv_obj_set_floating(shield, true);
        lv_obj_set_scrollable(shield, false);
        lv_obj_set_click_focusable(shield, false);
        lv_obj_set_gesture_bubble(shield, false);
        lv_obj_delete_delayed(shield, dur_ms);
    }
}

void ui_anim_modal_show(lv_obj_t *backdrop, lv_obj_t *card, uint32_t dur_ms)
{
    if (!backdrop || !lv_obj_is_valid(backdrop)) return;
    ui_anim_cancel(backdrop);
    lv_obj_set_hidden(backdrop, false);
    lv_obj_move_foreground(backdrop);

    if (dur_ms == 0) return;

    lv_obj_set_style_opa(backdrop, LV_OPA_TRANSP, 0);
    start_prop_anim(backdrop, exec_opa, LV_OPA_TRANSP, LV_OPA_COVER,
                    dur_ms > 40 ? dur_ms - 30 : dur_ms, 0,
                    lv_anim_path_ease_out, on_enter_completed, NULL);

    if (card && lv_obj_is_valid(card)) {
        ui_anim_cancel(card);
        lv_obj_set_style_translate_y(card, 28, 0);
        start_prop_anim(card, exec_translate_y, 28, 0, dur_ms, 0,
                        lv_anim_path_ease_out, on_enter_completed, NULL);
    }
}

void ui_anim_modal_hide(lv_obj_t *backdrop, lv_obj_t *card, uint32_t dur_ms)
{
    if (!backdrop || !lv_obj_is_valid(backdrop)) return;
    if (lv_obj_is_hidden(backdrop) || dur_ms == 0) {
        if (card) ui_anim_cancel(card);
        ui_anim_cancel(backdrop);
        lv_obj_set_hidden(backdrop, true);
        return;
    }

    if (card && lv_obj_is_valid(card)) {
        lv_anim_delete(card, exec_translate_y);
        int32_t cy = lv_obj_get_style_translate_y(card, 0);
        start_prop_anim(card, exec_translate_y, cy, 18, dur_ms, 0,
                        lv_anim_path_ease_in, NULL, NULL);
    }
    ui_anim_leave_hide(backdrop, 0, 0, dur_ms, NULL);
}

void ui_anim_translate_y(lv_obj_t *obj, int32_t target_y, uint32_t dur_ms)
{
    if (!obj || !lv_obj_is_valid(obj)) return;
    lv_anim_delete(obj, exec_translate_y);
    int32_t cur_y = lv_obj_get_style_translate_y(obj, 0);
    if (dur_ms == 0 || cur_y == target_y) {
        lv_obj_set_style_translate_y(obj, target_y, 0);
        return;
    }
    start_prop_anim(obj, exec_translate_y, cur_y, target_y, dur_ms, 0,
                    lv_anim_path_ease_out, NULL, NULL);
}

void ui_anim_toast_lifecycle(lv_obj_t *toast, uint32_t hold_ms)
{
    if (!toast || !lv_obj_is_valid(toast)) return;

    /* 1. 入场：从下方 24px 轻盈上浮并淡入（180ms），完成后在回调中衔接停留与退场 */
    lv_obj_set_style_translate_y(toast, 24, 0);
    lv_obj_set_style_opa(toast, LV_OPA_TRANSP, 0);
    start_prop_anim(toast, exec_translate_y, 24, 0, 180, 0,
                    lv_anim_path_ease_out, NULL, NULL);
    start_prop_anim(toast, exec_opa, LV_OPA_TRANSP, LV_OPA_COVER, 180, 0,
                    lv_anim_path_ease_out, on_toast_in_completed, (void *)(uintptr_t)hold_ms);
}
