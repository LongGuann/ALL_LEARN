/**
 * @file    hal_display.h
 * @brief   硬件抽象层显示、输入设备与时钟接口声明
 * @details 屏蔽 PC 仿真端（X11 窗口与键鼠）与 RK3568 目标板（Linux Framebuffer 与 evdev 触摸屏）的底层驱动差异。
 */

#ifndef __HAL_DISPLAY_H__
#define __HAL_DISPLAY_H__

#include <stdbool.h>
#include <stdint.h>

/**
 * @brief  初始化 LVGL 核心、显示后端及输入设备驱动
 * @param  title   窗口标题字符串（仅 IM_TARGET_PC 窗口模式生效）
 * @param  width   窗口宽度（单位：像素，仅 IM_TARGET_PC 模式生效）
 * @param  height  窗口高度（单位：像素，仅 IM_TARGET_PC 模式生效）
 * @return true 初始化成功，false 初始化失败
 */
bool hal_display_init(const char *title, int width, int height);

/**
 * @brief  反初始化显示驱动并释放 LVGL 资源
 */
void hal_display_deinit(void);

/**
 * @brief  获取系统单调递增的毫秒级时间戳（供 LVGL 时基回调与超时计算使用）
 * @return 单调毫秒时间戳（回绕周期约 49.7 天）
 */
uint32_t hal_millis(void);

/**
 * @brief  毫秒级休眠，被 POSIX 信号中断时自动补足剩余时长
 * @param  ms  休眠时长（单位：毫秒）
 */
void hal_sleep_ms(uint32_t ms);

/**
 * @brief  获取当前编译目标对应的显示后端标识名称
 * @return 后端名称只读字符串（如 "PC-X11" 或 "RK3568-FBDEV"）
 */
const char *hal_backend_name(void);

#endif /* __HAL_DISPLAY_H__ */
