/**
 * @file    app_ui.h
 * @brief   客户端 UI 抽象层统一接口定义
 * @details 通过编译选项 UI_BACKEND（NATIVE / SQUARELINE）切换不同 UI 后端实现，
 *          使网络、媒体、游戏及硬件业务层与具体界面实现解耦。
 */
#ifndef __APP_UI_H__
#define __APP_UI_H__

#include <stdbool.h>
#include <stdint.h>

#include "lvgl.h"
#include "net/http_service.h"
#include "protocol.h"
#include "ui_manager.h"

/**
 * @brief 主工作台侧边导航标签页索引枚举
 */
typedef enum {
    APP_TAB_HOME     = 0,  /* APP_TAB_HOME: 首页总览标签页 */
    APP_TAB_CHAT     = 1,  /* APP_TAB_CHAT: 即时聊天标签页 */
    APP_TAB_AI       = 2,  /* APP_TAB_AI: AI 助手会话标签页 */
    APP_TAB_GAMES    = 3,  /* APP_TAB_GAMES: 联网与本地游戏标签页 */
    APP_TAB_MUSIC    = 4,  /* APP_TAB_MUSIC: 本地音乐播放器标签页 */
    APP_TAB_VIDEO    = 5,  /* APP_TAB_VIDEO: 本地视频播放器标签页 */
    APP_TAB_SETTINGS = 6   /* APP_TAB_SETTINGS: 个人资料与系统设置标签页 */
} app_tab_t;

/**
 * @brief 聊天会话类型枚举
 */
typedef enum {
    SESSION_CHATROOM = 0,  /* SESSION_CHATROOM: TCP 公共群聊频道 */
    SESSION_AI       = 1,  /* SESSION_AI: 云端 AI 多轮对话频道 */
    SESSION_PRIVATE  = 2   /* SESSION_PRIVATE: UDP 点对点私聊频道 */
} session_type_t;

/**
 * @brief UI 层向上层业务模块派发用户交互动作的回调函数表
 */
typedef struct {
    /* 认证与会话生命周期回调 */
    void (*on_login)(const char *account, const char *password);                         /* on_login: 提交账号与密码发起登录 */
    void (*on_register)(const char *account, const char *password, const char *nickname);/* on_register: 提交账号、密码与昵称发起注册 */
    void (*on_logout)(void);                                                             /* on_logout: 退出当前账号登录状态 */

    /* 系统信息与硬件控制回调 */
    void (*on_refresh_weather)(void);                                                    /* on_refresh_weather: 触发异步天气刷新请求 */
    void (*on_select_weather_location)(const weather_location_t *location);
    void (*on_update_profile)(const char *new_signature, uint8_t new_avatar_id);         /* on_update_profile: 更新个人签名与头像槽位编号 */
    void (*on_toggle_led)(bool enabled);                                                 /* on_toggle_led: 切换板载 LED 开关状态 */

    /* 即时通讯与 AI 对话回调 */
    void (*on_select_session)(const char *channel, session_type_t type, const user_info_t *peer); /* on_select_session: 切换当前聊天会话 */
    void (*on_send_message)(const char *channel, session_type_t type,
                            const user_info_t *peer, const char *text);                  /* on_send_message: 向指定会话发送文本消息 */
    void (*on_clear_ai_history)(void);                                                   /* on_clear_ai_history: 清空 AI 多轮对话上下文 */

    /* 联网五子棋对战信令回调 */
    void (*on_game_send)(const char *action, const char *to_account, int x, int y, int stone); /* on_game_send: 发送对局动作及落子坐标/棋色 */
} app_ui_callbacks_t;

/**
 * @brief  初始化当前编译选定的 UI 后端并构建根视图树
 * @param  screen    LVGL 根屏幕对象指针
 * @param  cbs       业务层事件回调函数表指针
 * @param  cfg       应用配置信息结构体指针
 * @param  local_ip  本机局域网 IP 字符串
 * @param  udp_port  本机 UDP P2P 监听端口
 */
void app_ui_init(lv_obj_t *screen, const app_ui_callbacks_t *cbs,
                 const app_config_t *cfg, const char *local_ip, uint16_t udp_port);

/**
 * @brief  切换显示登录/注册页面并隐藏主工作台
 */
void app_ui_show_login(void);

/**
 * @brief  切换显示主工作台界面并隐藏登录页面
 */
void app_ui_show_shell(void);

/**
 * @brief  切换主工作台当前激活的功能标签页
 * @param  tab  目标标签页枚举值
 */
void app_ui_switch_tab(app_tab_t tab);

/**
 * @brief  更新登录页服务端连接状态指示灯与提示文本
 * @param  connected    是否已建立 TCP 连接
 * @param  status_text  连接状态描述文本
 */
void app_ui_set_conn_state(bool connected, const char *status_text);

/**
 * @brief  在登录页表单底部显示校验或应答提示信息
 * @param  msg       提示内容字符串
 * @param  is_error  是否为错误告警样式
 */
void app_ui_set_login_tip(const char *msg, bool is_error);

/**
 * @brief  将登录页切回登录表单并回填已注册账号
 * @param  account  需预填的账号字符串
 */
void app_ui_switch_to_login_form(const char *account);

/**
 * @brief  同步当前登录用户的基本资料到主工作台各视图
 * @param  self  当前登录用户信息结构体指针
 */
void app_ui_set_self_user(const user_info_t *self);

/**
 * @brief  刷新界面展示的实时天气与预报信息
 * @param  info  天气数据结构体指针
 */
void app_ui_update_weather(const weather_info_t *info);
void app_ui_set_weather_location(const weather_location_t *location);

/**
 * @brief  刷新顶部状态栏与首页硬件运行状态
 * @param  soc_temp_c  SoC 当前温度（单位：摄氏度）
 * @param  tcp_online  TCP 服务端在线标志
 * @param  local_ip    本机 IP 字符串
 * @param  udp_port    本机 UDP 监听端口
 */
void app_ui_update_hw(double soc_temp_c, bool tcp_online, const char *local_ip, uint16_t udp_port);

/**
 * @brief  刷新在线好友列表与联系人视图
 * @param  users         在线用户数组首地址
 * @param  count         在线用户数量
 * @param  self_account  本机当前登录账号，用于过滤自身条目
 */
void app_ui_update_online_users(const user_info_t *users, int count, const char *self_account);

/**
 * @brief  打开并切换到指定的聊天或 AI 会话
 * @param  type  目标会话类型
 * @param  peer  私聊对端用户信息指针，非私聊会话可为 NULL
 */
void        app_ui_open_chat_session(session_type_t type, const user_info_t *peer);

/**
 * @brief  清空当前聊天窗口中的全部消息气泡控件
 */
void        app_ui_chat_clear_messages(void);

/**
 * @brief  在当前聊天窗口末尾追加一条消息气泡
 * @param  sender_name  发送者显示名称
 * @param  content      消息正文字符串
 * @param  is_self      是否为本端发送的消息（true 靠右，false 靠左）
 */
void        app_ui_chat_append_message(const char *sender_name, const char *content, bool is_self);

/**
 * @brief  控制聊天窗口中的异步加载指示器显隐状态
 * @param  loading  true 显示加载中，false 移除加载指示器
 */
void        app_ui_chat_set_loading(bool loading);

/**
 * @brief  获取当前激活聊天会话的频道标识字符串
 * @return 频道标识只读字符串指针（如 "ai"、"chatroom" 或对端账号）
 */
const char *app_ui_chat_current_channel(void);

/* 聊天或 AI 会话是否正在工作台中显示。 */
bool app_ui_chat_is_visible(void);

/**
 * @brief  向游戏界面转发远端联网五子棋对战信令事件
 * @param  ev  跨线程事件队列传递的 UI 事件指针
 */
void app_ui_on_game_event(const ui_event_t *ev);

#endif /* __APP_UI_H__ */
