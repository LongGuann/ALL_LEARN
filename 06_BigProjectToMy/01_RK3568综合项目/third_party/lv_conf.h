#ifndef LV_CONF_H
#define LV_CONF_H

/* RK3568 Smart IM Terminal - LVGL 9.6 Configuration */
#define LV_COLOR_FORMAT_DEFAULT LV_COLOR_FORMAT_XRGB8888
#define LV_USE_OS               LV_OS_NONE

/* 使用标准 C 库内存/字符串管理，方便后续 Valgrind / ASan 内存查漏 */
#define LV_USE_STDLIB_MALLOC    LV_STDLIB_CLIB
#define LV_USE_STDLIB_STRING    LV_STDLIB_CLIB
#define LV_USE_STDLIB_SPRINTF   LV_STDLIB_CLIB

#define LV_DEF_REFR_PERIOD      16
#define LV_DPI_DEF              130

/* 软件渲染与布局引擎 */
#define LV_USE_DRAW_SW          1
#define LV_DRAW_SW_COMPLEX      1
#define LV_USE_FLEX             1
#define LV_USE_GRID             1

/* 日志与断言 */
#define LV_USE_LOG              1
#define LV_LOG_LEVEL            LV_LOG_LEVEL_WARN
#define LV_LOG_PRINTF           1
#define LV_USE_ASSERT_NULL      1
#define LV_USE_ASSERT_MALLOC    1

/* 基础英文字体 (Phase 4 将再开启 FreeType 动态加载中文字库) */
#define LV_FONT_MONTSERRAT_14   1
#define LV_FONT_MONTSERRAT_16   1
#define LV_FONT_MONTSERRAT_20   1
#define LV_FONT_MONTSERRAT_28   1
#define LV_FONT_DEFAULT         LV_FONT_DEFAULT_MONTSERRAT_16

/* 主题与常用组件 */
#define LV_USE_THEME_DEFAULT    1
#define LV_USE_THEME_SIMPLE     1
#define LV_USE_IME_PINYIN       1
#define LV_IME_PINYIN_USE_DEFAULT_DICT 1

#define LV_USE_PNG              0
#define LV_USE_LODEPNG          1
#define LV_USE_TJPGD            1
#if defined(IM_TARGET_PC)
    #define LV_USE_FREETYPE                 1
    #define LV_FREETYPE_USE_LVGL_PORT       0
    #define LV_FREETYPE_CACHE_FT_GLYPH_CNT  512
    #define LV_FREETYPE_CACHE_FT_GLYPH_L1   1
    #define LV_USE_TINY_TTF                 0
#elif defined(IM_TARGET_RK3568)
    /* RK3568 静态构建：零外部依赖，通过 mmap 映射 TTF + LVGL 内置 TinyTTF 流畅渲染中文 */
    #define LV_USE_FREETYPE                 0
    #define LV_USE_TINY_TTF                 1
    #define LV_TINY_TTF_FILE_SUPPORT        0
    #define LV_TINY_TTF_CACHE_GLYPH_CNT     512
    #define LV_TINY_TTF_CACHE_KERNING_CNT   256
#endif
#define LV_USE_THORVG           0
#define LV_USE_SVG              0
#define LV_USE_LOTTIE           0
#define LV_BUILD_EXAMPLES       0
#define LV_BUILD_DEMOS          0

/* 按目标平台自动切换显示与输入驱动后端 */
#if defined(IM_TARGET_PC)
    #define LV_USE_X11              1
    #define LV_X11_DOUBLE_BUFFER    1
    #define LV_X11_DIRECT_EXIT      1
    #define LV_X11_RENDER_MODE      LV_DISPLAY_RENDER_MODE_DIRECT
#elif defined(IM_TARGET_RK3568)
    #define LV_USE_LINUX_FBDEV          1
    #define LV_LINUX_FBDEV_RENDER_MODE  LV_DISPLAY_RENDER_MODE_PARTIAL
    #define LV_LINUX_FBDEV_BUFFER_COUNT 1
    #define LV_USE_EVDEV                1
#endif

#endif /* LV_CONF_H */
