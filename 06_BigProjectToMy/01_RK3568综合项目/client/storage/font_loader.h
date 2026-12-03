/**
 * @file    font_loader.h
 * @brief   动态中文字库加载与多字号访问接口声明
 * @details 支持 FreeType 与 TinyTTF（mmap 映射）双后端按需渲染 UTF-8 中文，
 *          并挂接 LVGL 内置 Montserrat 字体作为 fallback 以支持 LV_SYMBOL_* 图标。
 */

#ifndef __FONT_LOADER_H__
#define __FONT_LOADER_H__

#include <stdbool.h>
#include "lvgl.h"

/**
 * @brief  初始化字库并加载 14/16/20/28/48px 五档中文字体
 * @param  ttf_path  首选 TrueType 字体文件路径，不可访问时自动按内置候选列表回退
 * @return true 至少核心字号加载成功，false 加载失败（调用方将自动获得内置英文字体）
 */
bool font_loader_init(const char *ttf_path);

/**
 * @brief  销毁全部已加载的动态字体实例并解除内存映射
 */
void font_loader_deinit(void);

/**
 * @brief  获取 14px 中文字体句柄（未加载时回退为 lv_font_montserrat_14）
 * @return 只读 LVGL 字体对象指针
 */
const lv_font_t *font_zh_14(void);

/**
 * @brief  获取 16px 中文字体句柄（未加载时回退为 lv_font_montserrat_16）
 * @return 只读 LVGL 字体对象指针
 */
const lv_font_t *font_zh_16(void);

/**
 * @brief  获取 20px 中文字体句柄（未加载时回退为 lv_font_montserrat_20）
 * @return 只读 LVGL 字体对象指针
 */
const lv_font_t *font_zh_20(void);

/**
 * @brief  获取 28px 中文字体句柄（未加载时回退为 lv_font_montserrat_28）
 * @return 只读 LVGL 字体对象指针
 */
const lv_font_t *font_zh_28(void);

/**
 * @brief  获取 48px 中文字体句柄（未加载时回退为 lv_font_montserrat_28）
 * @return 只读 LVGL 字体对象指针
 */
const lv_font_t *font_zh_48(void);

#endif /* __FONT_LOADER_H__ */
