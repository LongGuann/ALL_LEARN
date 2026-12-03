/**
 * @file    font_loader.c
 * @brief   动态中文字库加载与内存生命周期管理实现
 * @details PC 端优先使用 LVGL FreeType 引擎，嵌入式端支持通过 mmap 零拷贝映射 TTF 文件供 TinyTTF 解析。
 */

#include "font_loader.h"

#include <errno.h>
#include <fcntl.h>
#include <string.h>
#include <sys/mman.h>
#include <sys/stat.h>
#include <unistd.h>

#include "log.h"

/* 各字号动态中文字体实例句柄，未加载或释放后为 NULL */
static lv_font_t *g_font_14 = NULL; /* g_font_14: 14px 字号字体实例（辅助标签、次要说明） */
static lv_font_t *g_font_16 = NULL; /* g_font_16: 16px 字号字体实例（正文、聊天气泡、按钮） */
static lv_font_t *g_font_20 = NULL; /* g_font_20: 20px 字号字体实例（卡片标题、导航项） */
static lv_font_t *g_font_28 = NULL; /* g_font_28: 28px 字号字体实例（页面主标题、核心指标） */
static lv_font_t *g_font_48 = NULL; /* g_font_48: 48px 字号字体实例（大号温度/时钟数字展示） */

#if defined(LV_USE_TINY_TTF) && LV_USE_TINY_TTF
/* TinyTTF 后端共享的只读 TTF 内存映射区域 */
static void  *g_ttf_mmap = NULL; /* g_ttf_mmap: mmap 映射的 TTF 文件基地址 */
static size_t g_ttf_size = 0;    /* g_ttf_size: 映射区域总字节长度（供 munmap 释放使用） */
#endif

/**
 * @brief  解析可用的中文字体文件路径，优先检查首选路径并依次探测回退路径
 * @param  preferred  调用方指定的首选 TTF 文件路径（可为 NULL）
 * @return 可读字体文件路径字符串，均不可读时返回 NULL
 */
static const char *resolve_font_path(const char *preferred)
{
    /* fallbacks: 按项目内相对路径到系统标准字体目录排序的候选字体列表 */
    static const char *fallbacks[] = {
        "assets/fonts/zh_sans.ttf",
        "../assets/fonts/zh_sans.ttf",
        "/usr/share/fonts/truetype/droid/DroidSansFallbackFull.ttf",
        "/usr/share/fonts/opentype/noto/NotoSansCJK-Regular.ttc",
        NULL
    };

    if (preferred && access(preferred, R_OK) == 0) {
        return preferred;
    }
    for (int i = 0; fallbacks[i] != NULL; i++) {
        if (access(fallbacks[i], R_OK) == 0) {
            return fallbacks[i];
        }
    }
    return NULL;
}

/**
 * @brief  加载中文字库并创建 14/16/20/28/48px 五档 LVGL 字体对象
 * @param  ttf_path  首选字体文件路径
 * @return true 加载成功，false 字体缺失或解析失败
 */
bool font_loader_init(const char *ttf_path)
{
    const char *path = resolve_font_path(ttf_path); /* path: 最终命中可读的字体文件路径 */
    if (!path) {
        LOG_W("[Font] 未找到中文字体文件，将临时降级为 LVGL 内置英文字体");
        return false;
    }

#if defined(LV_USE_FREETYPE) && LV_USE_FREETYPE
    g_font_14 = lv_freetype_font_create(path, LV_FREETYPE_FONT_RENDER_MODE_BITMAP, 14, LV_FREETYPE_FONT_STYLE_NORMAL);
    g_font_16 = lv_freetype_font_create(path, LV_FREETYPE_FONT_RENDER_MODE_BITMAP, 16, LV_FREETYPE_FONT_STYLE_NORMAL);
    g_font_20 = lv_freetype_font_create(path, LV_FREETYPE_FONT_RENDER_MODE_BITMAP, 20, LV_FREETYPE_FONT_STYLE_NORMAL);
    g_font_28 = lv_freetype_font_create(path, LV_FREETYPE_FONT_RENDER_MODE_BITMAP, 28, LV_FREETYPE_FONT_STYLE_NORMAL);
    g_font_48 = lv_freetype_font_create(path, LV_FREETYPE_FONT_RENDER_MODE_BITMAP, 48, LV_FREETYPE_FONT_STYLE_NORMAL);

    if (!g_font_16) {
        LOG_E("[Font] FreeType 加载字体失败: %s", path);
        font_loader_deinit();
        return false;
    }
    /* 将 LVGL 内置 Montserrat 设为 fallback，使缺失的 LV_SYMBOL_* 私有区图标字形自动回退渲染 */
    if (g_font_14) g_font_14->fallback = &lv_font_montserrat_14;
    if (g_font_16) g_font_16->fallback = &lv_font_montserrat_16;
    if (g_font_20) g_font_20->fallback = &lv_font_montserrat_20;
    if (g_font_28) g_font_28->fallback = &lv_font_montserrat_28;
    if (g_font_48) g_font_48->fallback = &lv_font_montserrat_28;

    LOG_I("[Font] FreeType 中文字库加载成功: %s (14/16/20/28/48px, 已启用图标 Fallback)", path);
    return true;

#elif defined(LV_USE_TINY_TTF) && LV_USE_TINY_TTF
    /* 通过只读私有 mmap 映射整份字库文件，避免将数兆字库拷贝至堆内存，同时供 5 个字号实例共享 */
    int fd = open(path, O_RDONLY); /* fd: 字体文件只读描述符，mmap 完成后即可关闭 */
    if (fd < 0) {
        LOG_E("[Font] open(%s) 失败: %s", path, strerror(errno));
        return false;
    }
    struct stat st; /* st: 字体文件元数据结构体，用于获取文件字节长度 */
    if (fstat(fd, &st) != 0 || st.st_size <= 0) {
        close(fd);
        return false;
    }
    void *mapped = mmap(NULL, (size_t)st.st_size, PROT_READ, MAP_PRIVATE, fd, 0); /* mapped: 映射后的进程虚拟内存地址 */
    close(fd);
    if (mapped == MAP_FAILED) {
        LOG_E("[Font] mmap(%s) 失败: %s", path, strerror(errno));
        return false;
    }

    g_ttf_mmap = mapped;
    g_ttf_size = (size_t)st.st_size;

    g_font_14 = lv_tiny_ttf_create_data(g_ttf_mmap, g_ttf_size, 14);
    g_font_16 = lv_tiny_ttf_create_data(g_ttf_mmap, g_ttf_size, 16);
    g_font_20 = lv_tiny_ttf_create_data(g_ttf_mmap, g_ttf_size, 20);
    g_font_28 = lv_tiny_ttf_create_data(g_ttf_mmap, g_ttf_size, 28);
    g_font_48 = lv_tiny_ttf_create_data(g_ttf_mmap, g_ttf_size, 48);

    if (!g_font_16) {
        LOG_E("[Font] TinyTTF 解析 mmap 字体失败: %s", path);
        font_loader_deinit();
        return false;
    }
    /* 挂接内置字体 fallback，保障嵌入式端 LV_SYMBOL_* 图标字形正常回退渲染 */
    if (g_font_14) g_font_14->fallback = &lv_font_montserrat_14;
    if (g_font_16) g_font_16->fallback = &lv_font_montserrat_16;
    if (g_font_20) g_font_20->fallback = &lv_font_montserrat_20;
    if (g_font_28) g_font_28->fallback = &lv_font_montserrat_28;
    if (g_font_48) g_font_48->fallback = &lv_font_montserrat_28;

    LOG_I("[Font] mmap + TinyTTF 中文字库映射成功: %s (%zu KB, 已启用图标 Fallback)",
          path, g_ttf_size / 1024);
    return true;
#else
    LOG_W("[Font] 未启用 FreeType 或 TinyTTF，使用内置英文字体");
    return false;
#endif
}

/**
 * @brief  按顺序销毁已创建的字体实例并释放底层 mmap 映射
 */
void font_loader_deinit(void)
{
#if defined(LV_USE_FREETYPE) && LV_USE_FREETYPE
    if (g_font_14) { lv_freetype_font_delete(g_font_14); g_font_14 = NULL; }
    if (g_font_16) { lv_freetype_font_delete(g_font_16); g_font_16 = NULL; }
    if (g_font_20) { lv_freetype_font_delete(g_font_20); g_font_20 = NULL; }
    if (g_font_28) { lv_freetype_font_delete(g_font_28); g_font_28 = NULL; }
    if (g_font_48) { lv_freetype_font_delete(g_font_48); g_font_48 = NULL; }
#elif defined(LV_USE_TINY_TTF) && LV_USE_TINY_TTF
    if (g_font_14) { lv_tiny_ttf_destroy(g_font_14); g_font_14 = NULL; }
    if (g_font_16) { lv_tiny_ttf_destroy(g_font_16); g_font_16 = NULL; }
    if (g_font_20) { lv_tiny_ttf_destroy(g_font_20); g_font_20 = NULL; }
    if (g_font_28) { lv_tiny_ttf_destroy(g_font_28); g_font_28 = NULL; }
    if (g_font_48) { lv_tiny_ttf_destroy(g_font_48); g_font_48 = NULL; }
    if (g_ttf_mmap) {
        munmap(g_ttf_mmap, g_ttf_size);
        g_ttf_mmap = NULL;
        g_ttf_size = 0;
    }
#endif
}

/**
 * @brief  获取 14px 中文字体，未就绪时返回内置 14px 字体
 * @return LVGL 字体对象指针
 */
const lv_font_t *font_zh_14(void) { return g_font_14 ? g_font_14 : &lv_font_montserrat_14; }

/**
 * @brief  获取 16px 中文字体，未就绪时返回内置 16px 字体
 * @return LVGL 字体对象指针
 */
const lv_font_t *font_zh_16(void) { return g_font_16 ? g_font_16 : &lv_font_montserrat_16; }

/**
 * @brief  获取 20px 中文字体，未就绪时返回内置 20px 字体
 * @return LVGL 字体对象指针
 */
const lv_font_t *font_zh_20(void) { return g_font_20 ? g_font_20 : &lv_font_montserrat_20; }

/**
 * @brief  获取 28px 中文字体，未就绪时返回内置 28px 字体
 * @return LVGL 字体对象指针
 */
const lv_font_t *font_zh_28(void) { return g_font_28 ? g_font_28 : &lv_font_montserrat_28; }

/**
 * @brief  获取 48px 中文字体，未就绪时返回内置 28px 字体
 * @return LVGL 字体对象指针
 */
const lv_font_t *font_zh_48(void) { return g_font_48 ? g_font_48 : &lv_font_montserrat_28; }
