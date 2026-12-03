/**
 * @file    hal_hw.c
 * @brief   RK3568 板载硬件外设控制实现（sysfs Thermal 与 GPIO）
 * @details LED 闪烁与蜂鸣器短鸣在独立分离线程中执行，避免 usleep 阻塞 LVGL 主事件循环。
 */

#include "hal_hw.h"

#include <fcntl.h>
#include <pthread.h>
#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#include "log.h"

/* RK3568 目标板 sysfs GPIO 引脚编号定义 */
#define RK3568_LED_GPIO     "120" /* RK3568_LED_GPIO: 板载状态指示 LED 对应的 GPIO 编号 */
#define RK3568_BUZZER_GPIO  "111" /* RK3568_BUZZER_GPIO: 板载有源蜂鸣器对应的 GPIO 编号 */

/* 模块硬件就绪与开关状态变量 */
static bool g_gpio_ready  = false; /* g_gpio_ready: sysfs GPIO 节点初始化状态，true 表示至少一路外设可用 */
static bool g_led_enabled = true;  /* g_led_enabled: 新消息 LED/蜂鸣器联动提醒开关，true 为开启 */

/**
 * @brief  向指定 sysfs 属性文件写入字符串值
 * @param  path  sysfs 文件绝对路径
 * @param  val   待写入的以空字符结尾的字符串
 * @return 0 写入成功，-1 打开或写入失败
 */
static int sysfs_write_str(const char *path, const char *val)
{
    int fd = open(path, O_WRONLY); /* fd: sysfs 属性文件只写描述符 */
    if (fd < 0) {
        return -1;
    }
    ssize_t n = write(fd, val, strlen(val));
    close(fd);
    return (n > 0) ? 0 : -1;
}

/**
 * @brief  导出指定编号的 sysfs GPIO 引脚并将其方向设置为输出模式
 * @param  gpio_num  GPIO 引脚编号字符串（如 "120"）
 * @return true 方向配置成功，false 节点不可访问或配置失败
 */
static bool export_gpio_out(const char *gpio_num)
{
    /* 若引脚此前已被导出，export 节点可能返回 EBUSY，因此以 direction 写入结果作为就绪判据 */
    sysfs_write_str("/sys/class/gpio/export", gpio_num);
    char dir_path[64]; /* dir_path: 目标 GPIO 的 direction 控制文件路径 */
    snprintf(dir_path, sizeof(dir_path), "/sys/class/gpio/gpio%s/direction", gpio_num);
    return (sysfs_write_str(dir_path, "out") == 0);
}

/**
 * @brief  初始化 RK3568 板载 LED 与蜂鸣器 GPIO 节点
 */
void hal_hw_init(void)
{
    bool led_ok = export_gpio_out(RK3568_LED_GPIO);    /* led_ok: LED 引脚导出及方向配置结果 */
    bool buz_ok = export_gpio_out(RK3568_BUZZER_GPIO); /* buz_ok: 蜂鸣器引脚导出及方向配置结果 */
    g_gpio_ready = (led_ok || buz_ok);
    if (g_gpio_ready) {
        LOG_I("[HAL HW] RK3568 板载硬件就绪 (LED=%s, Buzzer=%s)",
              led_ok ? "OK" : "N/A", buz_ok ? "OK" : "N/A");
    } else {
        LOG_D("[HAL HW] 当前处于 PC 仿真环境（无 sysfs GPIO 节点），消息提醒将以日志模拟");
    }
}

/**
 * @brief  轮询 Linux thermal_zone0~5 读取有效 SoC 温度
 * @return 摄氏温度值（有效区间 1.0~120.0℃），读取失败时返回 42.0℃ 兜底值
 */
double hal_hw_read_soc_temp(void)
{
    /* 优先读取 thermal_zone0（RK3568 SoC 传感器），并向后兼容 PC 多温区布局 */
    for (int i = 0; i < 6; i++) {
        char path[64]; /* path: 当前遍历的 thermal_zone 温度文件路径 */
        snprintf(path, sizeof(path), "/sys/class/thermal/thermal_zone%d/temp", i);
        int fd = open(path, O_RDONLY);
        if (fd < 0) continue;

        char buf[32] = {0}; /* buf: 原始毫摄氏度文本读取缓冲区 */
        ssize_t n = read(fd, buf, sizeof(buf) - 1);
        close(fd);
        if (n > 0) {
            long milli_c = strtol(buf, NULL, 10); /* milli_c: 内核上报的毫摄氏度整数值 */
            if (milli_c > 1000 && milli_c < 120000) {
                return (double)milli_c / 1000.0;
            }
        }
    }
    return 42.0;
}

/**
 * @brief  异步执行 LED 双闪与蜂鸣器单次短鸣的工作线程函数
 * @param  arg  线程参数（未使用）
 * @return 固定返回 NULL
 */
static void *led_blink_thread(void *arg)
{
    (void)arg;
    char led_val[64], buz_val[64]; /* led_val/buz_val: LED 与蜂鸣器电平控制 value 节点路径 */
    snprintf(led_val, sizeof(led_val), "/sys/class/gpio/gpio%s/value", RK3568_LED_GPIO);
    snprintf(buz_val, sizeof(buz_val), "/sys/class/gpio/gpio%s/value", RK3568_BUZZER_GPIO);

    for (int i = 0; i < 2; i++) {
        sysfs_write_str(led_val, "1");
        if (i == 0) sysfs_write_str(buz_val, "1");
        usleep(80 * 1000);
        sysfs_write_str(led_val, "0");
        if (i == 0) sysfs_write_str(buz_val, "0");
        usleep(80 * 1000);
    }
    return NULL;
}

/**
 * @brief  设置 LED 与蜂鸣器新消息提醒开关
 * @param  enabled  true 开启提醒，false 关闭提醒
 */
void hal_hw_set_led_enabled(bool enabled)
{
    g_led_enabled = enabled;
    LOG_I("[HAL HW] LED/蜂鸣器新消息提醒已%s", enabled ? "开启" : "关闭");
}

/**
 * @brief  获取当前 LED 与蜂鸣器提醒开关状态
 * @return true 已开启，false 已关闭
 */
bool hal_hw_is_led_enabled(void)
{
    return g_led_enabled;
}

/**
 * @brief  触发一次新消息板载外设提醒；有硬件节点时创建分离线程异步驱动
 */
void hal_hw_notify_new_message(void)
{
    if (!g_led_enabled) {
        return;
    }
    if (!g_gpio_ready) {
        LOG_D("[HAL HW] <模拟板载提示> LED 闪烁 + 蜂鸣器短鸣");
        return;
    }
    pthread_t tid; /* tid: 异步闪烁与鸣响分离线程句柄 */
    if (pthread_create(&tid, NULL, led_blink_thread, NULL) == 0) {
        pthread_detach(tid);
    }
}
