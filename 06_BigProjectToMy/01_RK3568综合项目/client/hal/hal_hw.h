/**
 * @file    hal_hw.h
 * @brief   RK3568 板载硬件外设接口声明（SoC 温度采集、LED 与蜂鸣器控制）
 * @details 基于 Linux sysfs 接口（thermal_zone 与 gpio）实现，PC 仿真环境无 GPIO 节点时自动降级为日志输出。
 */

#ifndef __HAL_HW_H__
#define __HAL_HW_H__

#include <stdbool.h>

/**
 * @brief  初始化板载 LED 与蜂鸣器 GPIO 节点并配置为输出方向
 */
void   hal_hw_init(void);

/**
 * @brief  通过 Linux thermal sysfs 读取 SoC 当前温度
 * @return SoC 温度值（单位：摄氏度），全部传感器不可读时返回默认兜底值
 */
double hal_hw_read_soc_temp(void);

/**
 * @brief  异步触发一次新消息硬件提醒（LED 闪烁与蜂鸣器短鸣），不阻塞调用线程
 */
void   hal_hw_notify_new_message(void);

/**
 * @brief  设置新消息硬件提醒总开关状态
 * @param  enabled  true 允许触发硬件提醒，false 禁用硬件提醒
 */
void   hal_hw_set_led_enabled(bool enabled);

/**
 * @brief  查询当前新消息硬件提醒开关状态
 * @return true 已开启，false 已关闭
 */
bool   hal_hw_is_led_enabled(void);

#endif /* __HAL_HW_H__ */
