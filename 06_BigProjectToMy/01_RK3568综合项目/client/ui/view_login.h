/**
 * @file    view_login.h
 * @brief   登录与账号注册独立视图模块接口
 * @details 提供全屏登录/注册表单、服务端连接态展示、顶部时钟温度栏及软键盘联动能力。
 */
#ifndef __VIEW_LOGIN_H__
#define __VIEW_LOGIN_H__

#include <stdbool.h>
#include "lvgl.h"

/**
 * @brief 登录视图向业务层提交认证请求的回调函数表
 */
typedef struct {
    void (*on_login)(const char *account, const char *password);                         /* on_login: 提交账号密码发起登录鉴权 */
    void (*on_register)(const char *account, const char *password, const char *nickname);/* on_register: 提交账号密码与昵称发起新用户注册 */
} view_login_callbacks_t;

/**
 * @brief  创建全屏登录/注册视图树并注册主题变更监听
 * @param  parent  父容器对象指针（通常为根屏幕）
 * @param  cbs     认证交互回调结构体指针
 * @return 登录视图根容器对象指针
 */
lv_obj_t *view_login_create(lv_obj_t *parent, const view_login_callbacks_t *cbs);

/**
 * @brief  切换到工作台前收起登录页软键盘
 */
void      view_login_hide_keyboard(void);

/**
 * @brief  更新登录卡片内的服务端 TCP 连接指示灯与状态文本
 * @param  connected    true 已连接（绿灯）；false 连接或重连中（琥珀灯）
 * @param  status_text  状态描述文本，为 NULL 时使用默认文案
 */
void      view_login_set_conn_state(bool connected, const char *status_text);

/**
 * @brief  更新表单底部的操作反馈或错误提示标签
 * @param  msg       提示文案
 * @param  is_error  true 红色告警样式；false 常规深灰样式
 */
void      view_login_set_tip(const char *msg, bool is_error);

/**
 * @brief  从注册模式切回登录表单，回填账号并提示注册成功
 * @param  account  注册成功的账号字符串（非空时自动填入账号框）
 */
void      view_login_switch_to_login(const char *account);

/**
 * @brief  刷新登录页顶部状态栏的时间、日期与 SoC 温度读数
 * @param  time_str  格式化时间字符串（如 "14:26"）
 * @param  date_str  格式化日期字符串（如 "11月26日 周四"）
 * @param  temp_c    SoC 温度（单位：摄氏度）
 */
void      view_login_update_topbar(const char *time_str, const char *date_str, double temp_c);

#endif /* __VIEW_LOGIN_H__ */
