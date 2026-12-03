/**
 * @file    ui_theme.c
 * @brief   客户端动态主题预设表、持久化存储与观察者通知实现
 * @details 主题索引以二进制整数持久化至 logs/theme.dat，启动时自动加载。
 */
#include "ui_theme.h"

#include <fcntl.h>
#include <sys/stat.h>
#include <unistd.h>

#include "log.h"

/* 内置 6 套主题配色预设表 */
static const ui_theme_preset_t g_presets[UI_THEME_COUNT] = {
    { "曜石黑", 0x111827, 0x374151, 0xE2E8F0, 0x94A3B8 },
    { "科技蓝", 0x2563EB, 0x1D4ED8, 0xDBEAFE, 0x93C5FD },
    { "樱花粉", 0xEC4899, 0xDB2777, 0xFCE7F3, 0xF9A8D4 },
    { "赤焰红", 0xDC2626, 0xB91C1C, 0xFEE2E2, 0xFCA5A5 },
    { "翡翠绿", 0x059669, 0x047857, 0xD1FAE5, 0x6EE7B7 },
    { "梦幻紫", 0x7C3AED, 0x6D28D9, 0xEDE9FE, 0xC4B5FD }
};

/* 主题运行时状态与监听器注册表 */
static int                 g_cur_theme_id = 0; /* g_cur_theme_id: 当前激活的主题索引（0 ~ UI_THEME_COUNT-1） */
static ui_theme_listener_t g_listeners[8];     /* g_listeners: 已注册的视图换肤回调数组（上限 8 个） */
static int                 g_listener_cnt = 0; /* g_listener_cnt: 当前有效监听器数量 */

/**
 * @brief  初始化主题引擎，尝试从 logs/theme.dat 读取历史保存的主题编号
 */
void ui_theme_init(void)
{
    int fd = open("logs/theme.dat", O_RDONLY); /* fd: 持久化主题文件描述符 */
    if (fd >= 0) {
        int saved = 0; /* saved: 从磁盘读取的主题索引值 */
        if (read(fd, &saved, sizeof(saved)) == (ssize_t)sizeof(saved) &&
            saved >= 0 && saved < UI_THEME_COUNT) {
            g_cur_theme_id = saved;
        }
        close(fd);
    }
    LOG_I("[Theme] 当前主题色: %s (id=%d)", g_presets[g_cur_theme_id].name, g_cur_theme_id);
}

/**
 * @brief  获取当前生效的主题编号
 * @return 当前主题索引（0 ~ UI_THEME_COUNT-1）
 */
int ui_theme_get_id(void)
{
    return g_cur_theme_id;
}

/**
 * @brief  获取当前生效的主题配色结构体
 * @return 当前主题配色只读指针
 */
const ui_theme_preset_t *ui_theme_current(void)
{
    return &g_presets[g_cur_theme_id];
}

/**
 * @brief  根据编号获取指定主题配色预设
 * @param  theme_id  目标主题编号，非法越界时返回默认 0 号主题
 * @return 目标主题配色只读指针
 */
const ui_theme_preset_t *ui_theme_get_preset(int theme_id)
{
    if (theme_id < 0 || theme_id >= UI_THEME_COUNT) {
        return &g_presets[0];
    }
    return &g_presets[theme_id];
}

/**
 * @brief  向主题引擎注册视图换肤回调监听器
 * @param  cb  非空监听器函数指针，超出容量 8 时静默忽略
 */
void ui_theme_register_listener(ui_theme_listener_t cb)
{
    if (!cb || g_listener_cnt >= 8) return;
    g_listeners[g_listener_cnt++] = cb;
}

/**
 * @brief  切换全局主题编号、写入持久化文件并广播通知所有监听视图
 * @param  theme_id  目标主题索引（0 ~ UI_THEME_COUNT-1）
 */
void ui_theme_set_id(int theme_id)
{
    if (theme_id < 0 || theme_id >= UI_THEME_COUNT) return;
    g_cur_theme_id = theme_id;

    mkdir("logs", 0755);
    int fd = open("logs/theme.dat", O_WRONLY | O_CREAT | O_TRUNC, 0644); /* fd: 主题持久化写入文件描述符 */
    if (fd >= 0) {
        ssize_t n = write(fd, &g_cur_theme_id, sizeof(g_cur_theme_id));
        (void)n;
        close(fd);
    }

    LOG_I("[Theme] 切换主题色 -> %s (#%06X)", g_presets[theme_id].name, g_presets[theme_id].primary);
    for (int i = 0; i < g_listener_cnt; i++) {
        if (g_listeners[i]) {
            g_listeners[i]();
        }
    }
}
