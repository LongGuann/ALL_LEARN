/**
 * @file    hal_display.c
 * @brief   硬件抽象层显示、输入与系统时钟模块实现
 * @details 支持通过编译宏 IM_TARGET_PC（X11）与 IM_TARGET_RK3568（fbdev + evdev）切换驱动后端，
 *          RK3568 端支持环境变量 LVGL_FBDEV 与 LVGL_EVDEV 覆盖默认设备节点。
 */

#include "hal_display.h"

#include <errno.h>
#include <stdlib.h>
#include <time.h>

#include "log.h"
#include "lvgl.h"

#if defined(IM_TARGET_PC)
#include <X11/Xlib.h>
#include <string.h>

/* PC 仿真窗口专用 24x24 经典箭头鼠标光标（BGRA8888，热点位于左上角 (0, 0)） */
#define PC_CURSOR_SIZE 24
static uint8_t        g_pc_cursor_buf[PC_CURSOR_SIZE * PC_CURSOR_SIZE * 4];
static lv_image_dsc_t g_pc_cursor_dsc;

/**
 * @brief  程序化生成 24x24 带深色描边与柔和阴影的白色箭头光标位图（零外部资源依赖）
 * @return 初始化完成的 LVGL 图像描述符指针
 */
static const lv_image_dsc_t *build_pc_mouse_cursor_dsc(void)
{
    /* '#' 深色描边，'W' 纯白填充，'S' 半透明阴影，'.' 全透明 */
    static const char *art[PC_CURSOR_SIZE] = {
        "#.......................",
        "##......................",
        "#W#.....................",
        "#WW#....................",
        "#WWW#...................",
        "#WWWW#..................",
        "#WWWWW#.................",
        "#WWWWWW#................",
        "#WWWWWWW#...............",
        "#WWWWWWWW#..............",
        "#WWWWWWWWW#.............",
        "#WWWWWWWWWW#............",
        "#WWWWWWWWWWW#...........",
        "#WWWWWW######...........",
        "#WWWWW#S................",
        "#WW#WW#S................",
        "#W#.#WW#S...............",
        "##..#WW#S...............",
        "#....#WW#S..............",
        ".....#WW#S..............",
        "......##S...............",
        "........................",
        "........................",
        "........................"
    };

    memset(g_pc_cursor_buf, 0, sizeof(g_pc_cursor_buf));
    for (int y = 0; y < PC_CURSOR_SIZE; y++) {
        for (int x = 0; x < PC_CURSOR_SIZE; x++) {
            uint8_t *p = &g_pc_cursor_buf[(y * PC_CURSOR_SIZE + x) * 4];
            char ch = art[y][x];
            if (ch == '#') {
                /* 深炭黑描边 (#0F172A) */
                p[0] = 0x2A; p[1] = 0x17; p[2] = 0x0F; p[3] = 0xFF;
            } else if (ch == 'W') {
                /* 高亮纯白箭头主体 (#FFFFFF) */
                p[0] = 0xFF; p[1] = 0xFF; p[2] = 0xFF; p[3] = 0xFF;
            } else if (ch == 'S') {
                /* 柔和半透明投影 */
                p[0] = 0x00; p[1] = 0x00; p[2] = 0x00; p[3] = 0x55;
            }
        }
    }

    g_pc_cursor_dsc.header.magic  = LV_IMAGE_HEADER_MAGIC;
    g_pc_cursor_dsc.header.cf     = LV_COLOR_FORMAT_ARGB8888;
    g_pc_cursor_dsc.header.flags  = 0;
    g_pc_cursor_dsc.header.w      = PC_CURSOR_SIZE;
    g_pc_cursor_dsc.header.h      = PC_CURSOR_SIZE;
    g_pc_cursor_dsc.header.stride = PC_CURSOR_SIZE * 4;
    g_pc_cursor_dsc.data_size     = sizeof(g_pc_cursor_buf);
    g_pc_cursor_dsc.data          = g_pc_cursor_buf;
    return &g_pc_cursor_dsc;
}
#endif

/* 当前已初始化的 LVGL 显示设备句柄 */
static lv_display_t *g_display = NULL; /* g_display: LVGL 主显示对象指针，未初始化或释放后为 NULL */

/**
 * @brief  基于 CLOCK_MONOTONIC 获取单调递增的毫秒级时间戳
 * @return 当前单调毫秒计数值
 */
uint32_t hal_millis(void)
{
    struct timespec now; /* now: 系统单调时钟秒与纳秒结构体 */
    clock_gettime(CLOCK_MONOTONIC, &now);
    return (uint32_t)((uint64_t)now.tv_sec * 1000U + (uint64_t)now.tv_nsec / 1000000U);
}

/**
 * @brief  毫秒级高精度休眠，处理 EINTR 信号打断并续睡剩余时间
 * @param  ms  目标休眠时长（单位：毫秒）
 */
void hal_sleep_ms(uint32_t ms)
{
    /* req: nanosleep 请求与剩余时间结构体，中断后由内核写回剩余时长 */
    struct timespec req = {
        .tv_sec  = (time_t)(ms / 1000U),
        .tv_nsec = (long)(ms % 1000U) * 1000000L
    };
    while (nanosleep(&req, &req) != 0 && errno == EINTR) {
        /* 捕获到 EINTR 时继续消耗 req 中剩余的休眠时间 */
    }
}

/**
 * @brief  返回当前目标平台的显示后端名称
 * @return 后端名称常量字符串
 */
const char *hal_backend_name(void)
{
#if defined(IM_TARGET_PC)
    return "PC-X11";
#elif defined(IM_TARGET_RK3568)
    return "RK3568-FBDEV";
#else
    return "UNKNOWN";
#endif
}

/**
 * @brief  初始化 LVGL 核心、目标平台显示后端与指针/键鼠输入设备
 * @param  title   PC 窗口标题（RK3568 模式下忽略）
 * @param  width   PC 窗口宽度（像素，RK3568 模式下忽略）
 * @param  height  PC 窗口高度（像素，RK3568 模式下忽略）
 * @return true 初始化成功，false 初始化失败
 */
bool hal_display_init(const char *title, int width, int height)
{
    lv_init();
    lv_tick_set_cb(hal_millis);

#if defined(IM_TARGET_PC)
    /* 先主动探测 X11 显示服务连接状态，避免无图形环境时底层驱动直接 abort */
    Display *probe = XOpenDisplay(NULL); /* probe: X11 连通性探测连接句柄 */
    if (!probe) {
        LOG_E("无法连接 X11 显示服务 (DISPLAY=%s)，请在图形桌面终端运行",
              getenv("DISPLAY") ? getenv("DISPLAY") : "(unset)");
        return false;
    }
    XCloseDisplay(probe);

    g_display = lv_x11_window_create(title ? title : "RK3568 Smart IM", width, height);
    if (!g_display) {
        LOG_E("创建 LVGL X11 窗口失败");
        return false;
    }
    lv_x11_inputs_create(g_display, build_pc_mouse_cursor_dsc());
    LOG_I("HAL 显示初始化完成: backend=%s, size=%dx%d (已启用 PC 鼠标光标)", hal_backend_name(), width, height);
    return true;

#elif defined(IM_TARGET_RK3568)
    (void)title;
    (void)width;
    (void)height;

    const char *fb_path = getenv("LVGL_FBDEV"); /* fb_path: Framebuffer 设备路径，默认 /dev/fb0 */
    if (!fb_path || fb_path[0] == '\0') {
        fb_path = "/dev/fb0";
    }
    g_display = lv_linux_fbdev_create();
    if (!g_display || lv_linux_fbdev_set_file(g_display, fb_path) != LV_RESULT_OK) {
        LOG_E("初始化 Framebuffer 失败: %s", fb_path);
        return false;
    }

    /* 默认绑定 RK3568 板载 Goodix 触摸节点 /dev/input/event6，允许环境变量覆盖或置空禁用 */
    const char *evdev_path = getenv("LVGL_EVDEV"); /* evdev_path: Linux evdev 触摸屏输入设备路径 */
    if (!evdev_path) {
        evdev_path = "/dev/input/event6";
    }
    if (evdev_path[0] != '\0') {
        lv_indev_t *touch = lv_evdev_create(LV_INDEV_TYPE_POINTER, evdev_path); /* touch: 触摸屏指针输入设备句柄 */
        if (!touch) {
            LOG_W("打开触摸输入设备失败: %s (可设置 LVGL_EVDEV 指定路径)", evdev_path);
        } else {
            lv_indev_set_display(touch, g_display);
            LOG_I("触摸设备就绪: %s", evdev_path);
        }
    }

    LOG_I("HAL 显示初始化完成: backend=%s, fb=%s", hal_backend_name(), fb_path);
    return true;
#else
    (void)title;
    (void)width;
    (void)height;
    LOG_E("未定义目标平台宏 (IM_TARGET_PC 或 IM_TARGET_RK3568)");
    return false;
#endif
}

/**
 * @brief  释放 LVGL 显示相关资源并清空全局显示句柄
 */
void hal_display_deinit(void)
{
#if !defined(IM_TARGET_PC)
    lv_deinit();
#endif
    g_display = NULL;
}
