/**
 * @file    ui_theme.h
 * @brief   客户端全局色板定义与动态主题切换引擎接口
 * @details 针对嵌入式 7 寸 LCD 屏幕定义高对比度基础色板，并提供 6 套运行时可切换、
 *          可落盘持久化的强调色预设及观察者广播机制。
 */
#ifndef __UI_THEME_H__
#define __UI_THEME_H__

#include <stdint.h>
#include "lvgl.h"

/* 基础语义色板定义（24 位 RGB 十六进制） */
#define UI_COLOR_BG          0xE2E8F0   /* 全局画布冷灰蓝背景色，突出白色卡片层次 */
#define UI_COLOR_SIDEBAR     0xF8FAFC   /* 侧边栏与顶部状态栏浅灰白底色 */
#define UI_COLOR_WHITE       0xFFFFFF   /* 卡片及主内容区纯白底色 */
#define UI_COLOR_SURFACE     0xEEF2F6   /* 对端气泡、次级按钮及输入框浅灰底色 */
#define UI_COLOR_SURFACE_SEL 0xE2E8F0   /* 列表选中态底色 */
#define UI_COLOR_BORDER      0xCBD5E1   /* 卡片外框与区域分割线常规边框色 */
#define UI_COLOR_BORDER_DARK 0x94A3B8   /* 输入框及次级控件高对比度边框色 */
#define UI_COLOR_INK         0x0F172A   /* 主标题与正文深色文字 */
#define UI_COLOR_INK_SOFT    0x334155   /* 次级正文文字色 */
#define UI_COLOR_MUTED       0x475569   /* 辅助描述与标签文字色 */
#define UI_COLOR_SUBTLE      0x64748B   /* 时间戳与弱提示灰字色 */
#define UI_COLOR_GREEN       0x16A34A   /* 在线/正常状态指示绿色 */
#define UI_COLOR_RED         0xDC2626   /* 错误/断开警告红色 */
#define UI_COLOR_AMBER       0xD97706   /* 连接中/重连提示琥珀色 */

/* 内置主题配色预设总数 */
#define UI_THEME_COUNT 6

/**
 * @brief 单套主题强调色配色方案结构体
 */
typedef struct {
    const char *name;           /* name: 主题中文名称 */
    uint32_t    primary;        /* primary: 主强调色（主按钮、选中胶囊、本端气泡与进度条） */
    uint32_t    primary_press;  /* primary_press: 主按钮按压态深色 */
    uint32_t    soft_bg;        /* soft_bg: 选中项柔和浅色背景 */
    uint32_t    soft_border;    /* soft_border: 强调态浅边框色 */
} ui_theme_preset_t;

/**
 * @brief 主题变更通知回调函数类型
 */
typedef void (*ui_theme_listener_t)(void);

/**
 * @brief  初始化主题引擎并尝试从本地持久化文件恢复上次选定的主题编号
 */
void                     ui_theme_init(void);

/**
 * @brief  获取当前生效的主题编号
 * @return 主题索引（0 ~ UI_THEME_COUNT-1）
 */
int                      ui_theme_get_id(void);

/**
 * @brief  切换当前主题配色、持久化保存并通知所有已注册视图刷新样式
 * @param  theme_id  目标主题编号（0 ~ UI_THEME_COUNT-1）
 */
void                     ui_theme_set_id(int theme_id);

/**
 * @brief  获取当前生效的主题配色结构体指针
 * @return 当前主题只读配置指针
 */
const ui_theme_preset_t *ui_theme_current(void);

/**
 * @brief  按编号查询指定主题配色预设
 * @param  theme_id  主题编号；越界时回退返回 0 号默认主题
 * @return 目标主题只读配置指针
 */
const ui_theme_preset_t *ui_theme_get_preset(int theme_id);

/**
 * @brief  注册主题变更监听器，切换主题时按注册顺序回调刷新界面（最多支持 8 个）
 * @param  cb  视图主题刷新回调函数指针
 */
void ui_theme_register_listener(ui_theme_listener_t cb);

/**
 * @brief  快捷获取当前主题的主强调色 LVGL 颜色值
 * @return 当前主强调色 lv_color_t 对象
 */
static inline lv_color_t ui_theme_primary_color(void)
{
    return lv_color_hex(ui_theme_current()->primary);
}

/**
 * @brief  快捷获取当前主题的浅色选中背景 LVGL 颜色值
 * @return 当前浅色选中底色 lv_color_t 对象
 */
static inline lv_color_t ui_theme_soft_color(void)
{
    return lv_color_hex(ui_theme_current()->soft_bg);
}

/**
 * @brief  为容器控件统一应用白底、描边与柔和悬浮阴影卡片样式
 * @param  card    目标 LVGL 容器对象指针
 * @param  radius  卡片圆角半径（单位：像素）
 */
static inline void ui_style_elevated_card(lv_obj_t *card, int radius)
{
    lv_obj_set_style_bg_color(card, lv_color_hex(UI_COLOR_WHITE), 0);
    lv_obj_set_style_border_color(card, lv_color_hex(UI_COLOR_BORDER), 0);
    lv_obj_set_style_border_width(card, 1, 0);
    lv_obj_set_style_radius(card, radius, 0);
    lv_obj_set_style_shadow_width(card, 14, 0);
    lv_obj_set_style_shadow_ofs_y(card, 3, 0);
    lv_obj_set_style_shadow_opa(card, LV_OPA_10, 0);
    lv_obj_set_style_shadow_color(card, lv_color_hex(0x0F172A), 0);
}

#endif /* __UI_THEME_H__ */
