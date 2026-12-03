/**
 * @file    avatar_assets.h
 * @brief   客户端头像位图资源管理与本地图片导入模块接口
 * @details 提供 8 个 64x64 ARGB8888 头像槽位：默认程序化生成卡通位图，
 *          支持导入本地 JPG/PNG/BMP/RAW 图片并持久化至 logs/ 与 assets/avatars/ 目录。
 */
#ifndef __AVATAR_ASSETS_H__
#define __AVATAR_ASSETS_H__

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include "lvgl.h"

/* 头像槽位总数、位图单边像素尺寸与目录扫描条目上限 */
#define AVATAR_IMG_COUNT 8
#define AVATAR_IMG_SIZE  64
#define AVATAR_SCAN_MAX  32

/**
 * @brief 本地可导入图片文件扫描条目结构体
 */
typedef struct {
    char     path[256]; /* path: 图片文件完整相对或绝对路径 */
    char     name[96];  /* name: 图片文件名（不含上级目录） */
    uint32_t size_kb;   /* size_kb: 文件体积（向上取整，单位：KB） */
} avatar_file_item_t;

/**
 * @brief  初始化全部 8 个 64x64 ARGB8888 头像位图槽位及 LVGL 图像描述符
 */
void avatar_assets_init(void);

/**
 * @brief  获取指定编号头像槽位对应的 LVGL 静态图像描述符
 * @param  avatar_id  头像槽位编号（自动对 AVATAR_IMG_COUNT 取模）
 * @return LVGL 图像描述符只读指针
 */
const lv_image_dsc_t *avatar_get_dsc(uint8_t avatar_id);

/**
 * @brief  获取指定头像槽位的中文显示名称
 * @param  avatar_id  头像槽位编号
 * @return 若已导入自定义图片则返回 "本地照片"，否则返回内置卡通名称
 */
const char *avatar_get_name(uint8_t avatar_id);

/**
 * @brief  查询指定头像槽位当前是否使用本地导入的自定义图片
 * @param  avatar_id  头像槽位编号
 * @return true 表示为自定义导入图片；false 表示为内置默认头像
 */
bool avatar_assets_is_custom(uint8_t avatar_id);

/**
 * @brief  从本地文件解码、居中方形裁剪并缩放导入至指定头像槽位（支持 PNG/JPG/BMP/RAW）
 * @param  slot_id    目标头像槽位编号
 * @param  file_path  源图片文件路径
 * @param  err_buf    失败原因输出缓冲区（可为 NULL）
 * @param  err_sz     err_buf 缓冲区字节大小
 * @return 0 导入成功；-1 读取或解码失败
 */
int avatar_assets_import_file(uint8_t slot_id, const char *file_path, char *err_buf, size_t err_sz);

/**
 * @brief  删除指定槽位的自定义持久化文件并恢复为内置程序化卡通头像
 * @param  slot_id  目标头像槽位编号
 */
void avatar_assets_reset_builtin(uint8_t slot_id);

/**
 * @brief  扫描指定目录中扩展名合法的常规图片文件列表
 * @param  dir_path   待扫描目录路径
 * @param  out        输出文件条目数组
 * @param  max_count  out 数组最大容量
 * @return 实际扫描到的图片文件数量
 */
int avatar_assets_scan_dir(const char *dir_path, avatar_file_item_t *out, int max_count);

/**
 * @brief  创建带圆形裁剪与描边的 LVGL 头像显示控件
 * @param  parent      父容器对象指针
 * @param  avatar_id   初始头像槽位编号
 * @param  display_px  圆形头像外框显示直径（单位：像素）
 * @return 创建完成的圆形头像容器对象指针
 */
lv_obj_t *avatar_widget_create(lv_obj_t *parent, uint8_t avatar_id, int display_px);

/**
 * @brief  更新已有头像控件所绑定的头像槽位并触发重绘
 * @param  avatar_box  由 avatar_widget_create() 创建的头像容器对象指针
 * @param  avatar_id   新的头像槽位编号
 */
void avatar_widget_set_id(lv_obj_t *avatar_box, uint8_t avatar_id);

#endif /* __AVATAR_ASSETS_H__ */
