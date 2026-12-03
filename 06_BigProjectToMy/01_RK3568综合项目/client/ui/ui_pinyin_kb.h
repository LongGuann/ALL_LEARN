/**
 * @file    ui_pinyin_kb.h
 * @brief   默认中文拼音输入软键盘封装组件接口声明
 * @details 基于 LVGL 内置 lv_ime_pinyin 与精简高频简体中文拼音词库，提供开箱即用的
 *          默认中文拼音输入软键盘（含顶部中/英一键切换栏、简体汉字候选条、空格上屏首字、
 *          显隐自动清理未上屏拼音及全局主题换肤适配）。
 */

#ifndef __UI_PINYIN_KB_H__
#define __UI_PINYIN_KB_H__

#include <stdbool.h>
#include "lvgl.h"

/**
 * @brief 中文拼音软键盘句柄类型（不透明指针）
 */
typedef struct ui_pinyin_kb_s ui_pinyin_kb_t;

/**
 * @brief  创建默认开启中文拼音输入的软键盘复合容器（顶部 42px 候选栏 + 底部 210px 键盘）
 * @param  parent           父级 LVGL 容器对象
 * @param  ready_cancel_cb  键盘确认（LV_EVENT_READY）或取消（LV_EVENT_CANCEL）事件回调，可为 NULL
 * @param  user_data        透传给 ready_cancel_cb 的用户上下文指针
 * @return 创建成功的中文拼音软键盘句柄，失败返回 NULL
 */
ui_pinyin_kb_t *ui_pinyin_kb_create(lv_obj_t *parent, lv_event_cb_t ready_cancel_cb, void *user_data);

/**
 * @brief  将中文拼音软键盘绑定到目标文本框并显示（自动重置残留拼音并恢复当前中/英模式）
 * @param  pkb  中文拼音软键盘句柄
 * @param  ta   目标 lv_textarea 控件指针
 */
void ui_pinyin_kb_show(ui_pinyin_kb_t *pkb, lv_obj_t *ta);

/**
 * @brief  隐藏中文拼音软键盘及候选栏，并清空未上屏拼音缓存
 * @param  pkb  中文拼音软键盘句柄
 */
void ui_pinyin_kb_hide(ui_pinyin_kb_t *pkb);

/**
 * @brief  切换中文拼音输入模式与英文直输模式（创建时默认 true = 中文输入）
 * @param  pkb         中文拼音软键盘句柄
 * @param  zh_enabled  true 启用中文拼音输入，false 切换为英文直输
 */
void ui_pinyin_kb_set_chinese(ui_pinyin_kb_t *pkb, bool zh_enabled);

/**
 * @brief  查询当前是否处于中文拼音输入模式
 * @param  pkb  中文拼音软键盘句柄
 * @return true 当前为中文拼音模式，false 为英文直输模式
 */
bool ui_pinyin_kb_is_chinese(const ui_pinyin_kb_t *pkb);

/**
 * @brief  同步应用当前全局主题强调色至“中文/EN”切换按钮与候选栏高亮样式
 * @param  pkb  中文拼音软键盘句柄
 */
void ui_pinyin_kb_apply_theme(ui_pinyin_kb_t *pkb);

/**
 * @brief  获取外层复合容器对象（用于定位对齐，例如底部贴边 LV_ALIGN_BOTTOM_MID）
 * @param  pkb  中文拼音软键盘句柄
 * @return 外层容器 LVGL 对象指针
 */
lv_obj_t *ui_pinyin_kb_get_container(ui_pinyin_kb_t *pkb);

#endif /* __UI_PINYIN_KB_H__ */
