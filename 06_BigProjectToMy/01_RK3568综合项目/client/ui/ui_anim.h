/**
 * @file    ui_anim.h
 * @brief   客户端统一界面过渡动画引擎接口声明
 * @details 基于 LVGL 9.6 lv_anim 与 translate_x/translate_y/opa 样式变换实现无布局冲突、
 *          可随时安全打断的页面切换、弹窗浮入/淡出、抽屉滑出、软键盘弹收及 Toast 动效，
 *          兼顾 PC 仿真端与 RK3568 嵌入式软件渲染的 60Hz 流畅度。
 */

#ifndef __UI_ANIM_H__
#define __UI_ANIM_H__

#include <stdint.h>
#include "lvgl.h"

/* 通用动画完成通知回调（无参数轻量形态） */
typedef void (*ui_anim_done_cb_t)(void);

/**
 * @brief  立即中止控件上正在运行的全部过渡动画并复位位移与不透明度
 * @param  obj  目标 LVGL 控件对象指针
 */
void ui_anim_cancel(lv_obj_t *obj);

/**
 * @brief  显示目标控件并执行平滑位移淡入动画（translate + opa，ease_out）
 * @param  obj      目标 LVGL 控件对象指针
 * @param  from_dx  起始水平位移偏移量（像素，正值从右进入，负值从左进入）
 * @param  from_dy  起始垂直位移偏移量（像素，正值从下进入，负值从上进入）
 * @param  dur_ms   动画时长（毫秒）
 */
void ui_anim_enter(lv_obj_t *obj, int32_t from_dx, int32_t from_dy, uint32_t dur_ms);

/**
 * @brief  执行位移淡出动画并在结束时自动隐藏目标控件、复位变换属性
 * @param  obj      目标 LVGL 控件对象指针
 * @param  to_dx    结束水平位移偏移量（像素）
 * @param  to_dy    结束垂直位移偏移量（像素）
 * @param  dur_ms   动画时长（毫秒）
 * @param  on_done  动画完全结束后的可选回调，可为 NULL
 */
void ui_anim_leave_hide(lv_obj_t *obj, int32_t to_dx, int32_t to_dy,
                        uint32_t dur_ms, ui_anim_done_cb_t on_done);

/**
 * @brief  纯滑动显示控件（仅 translate 位移，不做透明度混合，适合软键盘与侧滑抽屉）
 * @param  obj      目标 LVGL 控件对象指针
 * @param  from_dx  起始水平偏移（像素）
 * @param  from_dy  起始垂直偏移（像素）
 * @param  dur_ms   动画时长（毫秒）
 */
void ui_anim_slide_show(lv_obj_t *obj, int32_t from_dx, int32_t from_dy, uint32_t dur_ms);

/**
 * @brief  纯滑动隐藏控件，动画结束后隐藏控件并复位位移
 * @param  obj      目标 LVGL 控件对象指针
 * @param  to_dx    目标水平偏移（像素）
 * @param  to_dy    目标垂直偏移（像素）
 * @param  dur_ms   动画时长（毫秒）
 * @param  on_done  动画结束后可选回调，可为 NULL
 */
void ui_anim_slide_hide(lv_obj_t *obj, int32_t to_dx, int32_t to_dy,
                        uint32_t dur_ms, ui_anim_done_cb_t on_done);

/**
 * @brief  在同级堆栈面板间执行方向性滑动淡入淡出，过渡期间屏蔽内容区触摸
 * @param  old_pane  当前显示的旧面板（可为 NULL）
 * @param  new_pane  即将显示的新面板
 * @param  from_dx   新面板入场起始水平偏移（像素）
 * @param  from_dy   新面板入场起始垂直偏移（像素）
 * @param  dur_ms    入场动画时长（毫秒）
 */
void ui_anim_switch_pane(lv_obj_t *old_pane, lv_obj_t *new_pane,
                         int32_t from_dx, int32_t from_dy, uint32_t dur_ms);

/**
 * @brief  打开模态弹窗：背景遮罩淡入 + 中心对话框浮入
 * @param  backdrop  全屏半透明遮罩容器
 * @param  card      对话框卡片容器（可为 NULL，仅遮罩淡入）
 * @param  dur_ms    动画时长（毫秒）
 */
void ui_anim_modal_show(lv_obj_t *backdrop, lv_obj_t *card, uint32_t dur_ms);

/**
 * @brief  关闭模态弹窗：背景淡出 + 对话框轻微下沉，完成后自动隐藏
 * @param  backdrop  全屏半透明遮罩容器
 * @param  card      对话框卡片容器（可为 NULL）
 * @param  dur_ms    动画时长（毫秒）
 */
void ui_anim_modal_hide(lv_obj_t *backdrop, lv_obj_t *card, uint32_t dur_ms);

/**
 * @brief  将控件的垂直变换偏移（translate_y）平滑过渡到指定目标值
 * @param  obj       目标 LVGL 控件对象指针
 * @param  target_y  目标 translate_y 值（像素）
 * @param  dur_ms    动画时长（毫秒）
 */
void ui_anim_translate_y(lv_obj_t *obj, int32_t target_y, uint32_t dur_ms);

/**
 * @brief  为 Toast 提示条执行上浮淡入、停留指定时长后自动淡出销毁的完整动效
 * @param  toast    已创建并对齐完成的 Toast 容器对象
 * @param  hold_ms  完全展示后的停留时长（毫秒）
 */
void ui_anim_toast_lifecycle(lv_obj_t *toast, uint32_t hold_ms);

#endif /* __UI_ANIM_H__ */
