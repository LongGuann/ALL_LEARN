/**
 * @file    ui_manager.h
 * @brief   跨线程安全 UI 事件队列与全局 Toast 提示接口
 * @details LVGL 非线程安全，所有后台线程（TCP/UDP/HTTP/硬件采集）须将刷新数据封装为
 *          ui_event_t 并通过 ui_post_event() 投递至互斥锁保护的环形队列，由 LVGL 主线程
 *          定时器统一消费并刷新界面控件。
 */
#ifndef __UI_MANAGER_H__
#define __UI_MANAGER_H__

#include <stdbool.h>
#include <stdint.h>

#include "net/http_service.h"
#include "protocol.h"

/* 单次在线列表同步事件支持携带的最大用户数 */
#define UI_MAX_ONLINE_USERS 32

/**
 * @brief 跨线程 UI 刷新事件类型枚举
 */
typedef enum {
    UI_EVT_NONE = 0,     /* UI_EVT_NONE: 无效空事件 */
    UI_EVT_TCP_STATE,    /* UI_EVT_TCP_STATE: TCP 连接状态变更（ok=true 已连接，false 断开重连中） */
    UI_EVT_REGISTER_ACK, /* UI_EVT_REGISTER_ACK: 注册应答（ok 表示成功与否，text 为提示信息） */
    UI_EVT_LOGIN_ACK,    /* UI_EVT_LOGIN_ACK: 登录应答（ok 表示成功与否，text 为提示，self_user 为本人资料） */
    UI_EVT_ONLINE_LIST,  /* UI_EVT_ONLINE_LIST: 在线用户列表更新（users[0..user_count-1]） */
    UI_EVT_CHAT_MSG,     /* UI_EVT_CHAT_MSG: 收到群聊或私聊文本消息（channel/from/nickname/text） */
    UI_EVT_WEATHER_DATA, /* UI_EVT_WEATHER_DATA: 异步天气数据返回（weather） */
    UI_EVT_AI_REPLY,     /* UI_EVT_AI_REPLY: 异步 AI 对话回复到达（ok/text） */
    UI_EVT_HW_TEMP,      /* UI_EVT_HW_TEMP: RK3568 SoC 温度周期采样更新（temp_c） */
    UI_EVT_GAME_MSG      /* UI_EVT_GAME_MSG: 联网五子棋对战信令（channel 为 action，from/nickname/game_*） */
} ui_event_type_t;

/**
 * @brief 跨线程传递的纯数据 UI 事件载荷结构体
 */
typedef struct {
    ui_event_type_t type;                       /* type: 事件类型枚举值 */
    bool            ok;                         /* ok: 布尔状态标志（连接态、应答成败或请求结果） */
    char            channel[32];                /* channel: 会话频道 ID 或游戏动作名（invite/accept/move/resign/restart） */
    char            from[32];                   /* from: 消息或事件发送方账号 */
    char            nickname[32];               /* nickname: 发送方显示昵称 */
    char            text[2048];                 /* text: 通用文本载荷（聊天内容、AI 回复或应答说明） */
    user_info_t     self_user;                  /* self_user: 登录鉴权成功后的当前用户资料 */
    int             user_count;                 /* user_count: users 数组中有效在线用户数量 */
    user_info_t     users[UI_MAX_ONLINE_USERS]; /* users: 在线用户快照数组 */
    weather_info_t  weather;                    /* weather: 异步拉取的天气信息载荷 */
    uintptr_t       weather_generation;        /* 对应的城市选择版本 */
    double          temp_c;                     /* temp_c: SoC 温度读数（单位：摄氏度） */
    int             game_x;                     /* game_x: 五子棋落子列坐标（0~14） */
    int             game_y;                     /* game_y: 五子棋落子行坐标（0~14） */
    int             game_stone;                 /* game_stone: 落子棋色标识（1 黑棋，2 白棋） */
} ui_event_t;

/**
 * @brief 主线程 UI 事件分发回调函数类型
 * @param ev  出队的只读事件结构体指针
 */
typedef void (*ui_event_handler_t)(const ui_event_t *ev);

/**
 * @brief  初始化 UI 事件环形队列并在 LVGL 主线程启动 30ms 轮询定时器
 * @param  handler  主线程事件分发处理回调函数
 */
void ui_manager_init(ui_event_handler_t handler);

/**
 * @brief  销毁轮询定时器并清空事件处理器引用
 */
void ui_manager_deinit(void);

/**
 * @brief  线程安全地向 UI 事件队列尾部投递一条事件（供后台工作线程调用）
 * @param  ev  待投递的事件结构体指针
 * @return 0 表示入队成功；-1 表示参数非法或队列已满
 */
int ui_post_event(const ui_event_t *ev);

/**
 * @brief  线程安全地从 UI 事件队列头部取出一条事件（供 LVGL 主线程轮询调用）
 * @param  out  接收事件数据的输出缓冲区指针
 * @return true 表示成功取出事件；false 表示参数非法或队列为空
 */
bool ui_pop_event(ui_event_t *out);

/**
 * @brief  在屏幕顶层底部居中弹出自动消失的悬浮提示条（仅限 LVGL 主线程调用）
 * @param  msg       待显示的提示文本
 * @param  is_error  true 使用错误警告配色，false 使用当前主题主色
 */
void ui_show_toast(const char *msg, bool is_error);

#endif /* __UI_MANAGER_H__ */
