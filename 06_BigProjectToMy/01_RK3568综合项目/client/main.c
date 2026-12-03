/**
 * @file    main.c
 * @brief   客户端程序主入口与业务编排模块
 * @details 负责初始化 HAL、字库、网络服务与 UI 后端，将后台异步事件统一投递至 LVGL 主线程消费，
 *          避免跨线程直接操作 LVGL 对象。
 */

#include <signal.h>
#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "hal/hal_display.h"
#include "hal/hal_hw.h"
#include "log.h"
#include "lvgl.h"
#include "media/media_player.h"
#include "net/http_service.h"
#include "net/tcp_client.h"
#include "net/udp_peer.h"
#include "storage/chat_store.h"
#include "storage/font_loader.h"
#include "ui/app_ui.h"
#include "ui/boot_splash.h"
#include "ui/ui_manager.h"

/* 客户端默认界面分辨率（单位：像素） */
#define SCREEN_WIDTH   1024
#define SCREEN_HEIGHT  600

/* 客户端进程级运行状态变量 */
static volatile sig_atomic_t g_running = 1;       /* g_running: 主事件循环运行标志，1 表示运行，收到退出信号置为 0 */
static app_config_t g_cfg;                        /* g_cfg: 从配置文件及命令行加载的全局运行配置 */
static weather_location_t g_weather_location;
static uintptr_t g_weather_generation = 1;
static user_info_t  g_self_user;                  /* g_self_user: 当前登录用户的账号与个人资料信息 */
static char         g_local_ip[16]     = "127.0.0.1"; /* g_local_ip: 本机对外通信 IPv4 地址字符串，用于 UDP P2P 寻址 */
static char         g_pending_reg[32]  = {0};     /* g_pending_reg: 待确认注册请求的账号缓存，成功后回填至登录输入框 */
static bool         g_is_logged_in     = false;   /* g_is_logged_in: 当前会话登录状态标志，true 表示已进入主界面 */

/**
 * @brief  进程终止信号处理函数
 * @param  sig  捕获到的 POSIX 信号编号（SIGINT / SIGTERM）
 */
static void on_signal(int sig)
{
    (void)sig;
    g_running = 0;
}

/**
 * @brief  后台天气 HTTP 请求完成回调，将结果封装并投递至 UI 事件队列
 * @param  info       解析后的天气数据结构指针
 * @param  user_data  投递此请求时的城市选择版本
 */
static void on_weather_bg_cb(const weather_info_t *info, void *user_data)
{
    ui_event_t ev; /* ev: 待投递至 LVGL 主线程的天气数据事件 */
    memset(&ev, 0, sizeof(ev));
    ev.type    = UI_EVT_WEATHER_DATA;
    ev.ok      = info->ok;
    ev.weather = *info;
    ev.weather_generation = (uintptr_t)user_data;
    ui_post_event(&ev);
}

static bool request_current_weather(void)
{
    if (http_service_request_weather_at_async(&g_weather_location, on_weather_bg_cb,
                                              (void *)g_weather_generation) == 0) {
        return true;
    }

    weather_info_t failed = {0};
    snprintf(failed.city, sizeof(failed.city), "%s", g_weather_location.city);
    app_ui_update_weather(&failed);
    return false;
}

#ifdef IM_USE_LIBCURL
/**
 * @brief  后台 AI HTTP 请求完成回调，将回复文本投递至 UI 事件队列
 * @param  ok         请求是否成功
 * @param  reply      AI 回复内容或错误说明字符串
 * @param  user_data  调用方透传上下文指针（未使用）
 */
static void on_ai_bg_cb(bool ok, const char *reply, void *user_data)
{
    (void)user_data;
    ui_event_t ev; /* ev: 待投递至 LVGL 主线程的 AI 回复事件 */
    memset(&ev, 0, sizeof(ev));
    ev.type = UI_EVT_AI_REPLY;
    ev.ok   = ok;
    snprintf(ev.text, sizeof(ev.text), "%s", reply ? reply : "");
    ui_post_event(&ev);
}
#endif

/**
 * @brief  硬件状态周期刷新定时器回调（5 秒周期）
 * @param  tmr  LVGL 定时器句柄（手动触发时可为 NULL）
 */
static void hw_temp_timer_cb(lv_timer_t *tmr)
{
    (void)tmr;
    double temp = hal_hw_read_soc_temp(); /* temp: 当前读取到的 SoC 温度（单位：摄氏度） */
    app_ui_update_hw(temp, tcp_client_is_connected(), g_local_ip, udp_peer_get_port());
}

/**
 * @brief  天气信息自动刷新定时器回调（30 分钟周期）
 * @param  tmr  LVGL 定时器句柄
 */
static void weather_auto_timer_cb(lv_timer_t *tmr)
{
    (void)tmr;
    if (g_is_logged_in) {
        request_current_weather();
    }
}

/**
 * @brief  处理 UI 发起的用户登录请求
 * @param  account   登录账号字符串
 * @param  password  登录密码字符串
 */
static void handle_ui_login(const char *account, const char *password)
{
    if (!tcp_client_is_connected()) {
        app_ui_set_login_tip("尚未连接到服务端，请先在 Ubuntu 启动 ./build/im_server", true);
        return;
    }
    tcp_client_send_login(account, password, g_local_ip, udp_peer_get_port());
}

/**
 * @brief  处理 UI 发起的新用户注册请求
 * @param  account   待注册账号字符串
 * @param  password  待注册密码字符串
 * @param  nickname  用户昵称字符串
 */
static void handle_ui_register(const char *account, const char *password, const char *nickname)
{
    if (!tcp_client_is_connected()) {
        app_ui_set_login_tip("尚未连接到服务端，请先启动 ./build/im_server", true);
        return;
    }
    snprintf(g_pending_reg, sizeof(g_pending_reg), "%s", account);
    tcp_client_send_register(account, password, nickname, g_local_ip, udp_peer_get_port());
}

/**
 * @brief  处理 UI 会话切换事件，清空消息区并加载本地最近历史记录
 * @param  channel  会话频道标识（如 "chatroom"、"ai" 或对端账号）
 * @param  type     会话类型枚举
 * @param  peer     私聊对端用户信息（非私聊会话可为 NULL）
 */
static void handle_select_session(const char *channel, session_type_t type, const user_info_t *peer)
{
    (void)peer;
    app_ui_chat_clear_messages();

    chat_record_t history[20]; /* history: 本地磁盘加载的最近 20 条会话历史记录缓冲区 */
    int n = chat_store_load_recent(g_self_user.account, channel, history, 20); /* n: 实际读出的历史记录条数 */
    for (int i = 0; i < n; i++) {
        app_ui_chat_append_message(history[i].sender, history[i].content, history[i].is_self != 0);
    }

    if (n == 0) {
        if (type == SESSION_AI) {
            app_ui_chat_append_message("AI 助手",
                "你好！我是 RK3568 终端内置 DeepSeek 智能助手，支持多轮上下文记忆，请问有什么可以帮您？",
                false);
        } else if (type == SESSION_CHATROOM) {
            app_ui_chat_append_message("系统", "已加入公共聊天室，可发送群聊或点右上角「发起五子棋」联网对战！", false);
        } else {
            app_ui_chat_append_message("系统", "已建立局域网 UDP P2P 私聊会话，也可点右上角邀请好友下五子棋！", false);
        }
    }
}

/**
 * @brief  处理 UI 触发的手动刷新天气请求
 */
static void handle_refresh_weather(void)
{
    if (request_current_weather()) {
        ui_show_toast("正在后台刷新实时天气...", false);
    } else {
        ui_show_toast("天气刷新暂不可用，请稍后重试", true);
    }
}

static void handle_select_weather_location(const weather_location_t *location)
{
    if (strcmp(g_weather_location.city, location->city) != 0 ||
        g_weather_location.latitude != location->latitude ||
        g_weather_location.longitude != location->longitude) {
        g_weather_location = *location;
        g_weather_generation++;
        app_ui_set_weather_location(location);
        LOG_I("[Weather] 已切换城市: %s", location->city);
    }

    if (weather_location_save(location) != 0) {
        LOG_W("[Weather] 无法保存天气位置: %s", location->city);
        ui_show_toast("天气城市已切换，保存失败", true);
    }
    request_current_weather();
}

/**
 * @brief  处理 UI 提交的个人资料更新请求并同步至服务端
 * @param  new_sig  更新后的个性签名字符串
 * @param  new_ava  更新后的头像编号
 */
static void handle_update_profile(const char *new_sig, uint8_t new_ava)
{
    snprintf(g_self_user.signature, sizeof(g_self_user.signature), "%s", new_sig ? new_sig : "");
    g_self_user.avatar_id = new_ava;
    tcp_client_send_profile_update(g_self_user.signature, g_self_user.avatar_id);
}

/**
 * @brief  处理 UI 切换板载 LED/蜂鸣器提醒开关事件
 * @param  enabled  true 开启硬件提醒，false 关闭硬件提醒
 */
static void handle_toggle_led(bool enabled)
{
    hal_hw_set_led_enabled(enabled);
}

/**
 * @brief  处理用户退出登录事件，停止媒体播放并重置 TCP 会话
 */
static void handle_logout(void)
{
    g_is_logged_in = false;
    media_shutdown();
    tcp_client_reconnect();
    app_ui_show_login();
    app_ui_set_login_tip("已安全退出登录", false);
    ui_show_toast("已退出当前账号", false);
}

/**
 * @brief  处理清空 AI 多轮对话上下文请求
 */
static void handle_clear_ai_history(void)
{
#ifdef IM_USE_LIBCURL
    http_ai_clear_history();
#else
    tcp_client_send_ai_req("", true);
#endif
}

/**
 * @brief  处理 UI 发送聊天消息事件，完成本地展示、持久化落盘及按会话类型路由发送
 * @param  channel  目标会话频道标识
 * @param  type     会话类型（AI / 公共聊天室 / 点对点私聊）
 * @param  peer     私聊目标用户信息（仅 SESSION_PRIVATE 有效）
 * @param  text     待发送的消息正文
 */
static void handle_send_message(const char *channel, session_type_t type,
                                const user_info_t *peer, const char *text)
{
    /* my_name: 优先取用户昵称作为展示发送者名，未设置昵称时回退为账号 */
    const char *my_name = g_self_user.nickname[0] ? g_self_user.nickname : g_self_user.account;

    app_ui_chat_append_message(my_name, text, true);
    chat_store_append(g_self_user.account, channel, my_name, text, true);

    if (type == SESSION_AI) {
        app_ui_chat_set_loading(true);
#ifdef IM_USE_LIBCURL
        http_service_ask_ai_async(text, on_ai_bg_cb, NULL);
#else
        if (tcp_client_send_ai_req(text, false) != 0) {
            app_ui_chat_set_loading(false);
            ui_show_toast("AI 请求失败：未连接服务端", true);
        }
#endif
    } else if (type == SESSION_CHATROOM) {
        if (tcp_client_send_chatroom_msg(text) != 0) {
            ui_show_toast("群聊发送失败：TCP 已断开", true);
        }
    } else if (type == SESSION_PRIVATE && peer) {
        /* 对端的回环地址在本机局域网会话中不可达，直接交给服务端转发。 */
        bool peer_loopback = strncmp(peer->ip, "127.", 4) == 0;
        bool local_loopback = strncmp(g_local_ip, "127.", 4) == 0;
        if ((peer_loopback && !local_loopback) ||
            udp_peer_send_msg(peer->ip, peer->udp_port,
                              g_self_user.account, my_name, text) != 0) {
            LOG_W("[Chat] UDP P2P 不可用，降级走 TCP 服务端私聊转发 -> %s", peer->account);
            if (tcp_client_send_private_msg(peer->account, text) != 0) {
                ui_show_toast("私聊发送失败：请检查网络连接", true);
            }
        }
    }
}

/**
 * @brief  处理 UI 发起的五子棋联机信令发送请求
 * @param  action      信令动作类型（如邀请、应答、落子、认输等）
 * @param  to_account  对手账号字符串
 * @param  x           棋盘列坐标（非落子信令可为 0）
 * @param  y           棋盘行坐标（非落子信令可为 0）
 * @param  stone       棋子颜色标识（1 黑子 / 2 白子）
 */
static void handle_game_send(const char *action, const char *to_account, int x, int y, int stone)
{
    if (tcp_client_send_game_msg(action, to_account, x, y, stone) != 0) {
        ui_show_toast("发送游戏信令失败：TCP 未连接", true);
    }
}

/**
 * @brief  LVGL 主线程事件分发回调，统一消费网络与后台线程投递的 UI 事件
 * @param  ev  从跨线程事件队列取出的事件结构指针
 */
static void on_ui_event(const ui_event_t *ev)
{
    switch (ev->type) {
        case UI_EVT_TCP_STATE:
            if (ev->ok) {
                udp_peer_get_local_ip(g_cfg.server_ip, g_local_ip, sizeof(g_local_ip));
            }
            app_ui_set_conn_state(ev->ok, ev->text);
            app_ui_update_hw(hal_hw_read_soc_temp(), ev->ok, g_local_ip, udp_peer_get_port());
            if (!ev->ok && g_is_logged_in) {
                ui_show_toast("与服务端连接断开，正在自动重连...", true);
            }
            break;

        case UI_EVT_REGISTER_ACK:
            if (ev->ok) {
                app_ui_switch_to_login_form(g_pending_reg);
                ui_show_toast("注册成功！现在可以直接登录", false);
            } else {
                app_ui_set_login_tip(ev->text[0] ? ev->text : "注册失败", true);
                ui_show_toast(ev->text[0] ? ev->text : "注册失败", true);
            }
            break;

        case UI_EVT_LOGIN_ACK:
            if (ev->ok) {
                g_is_logged_in = true;
                g_self_user    = ev->self_user;
                app_ui_set_self_user(&g_self_user);
                app_ui_update_hw(hal_hw_read_soc_temp(), true, g_local_ip, udp_peer_get_port());
                app_ui_show_shell();
                ui_show_toast("登录成功，欢迎回来！", false);

                request_current_weather();
                tcp_client_send_online_list_req();
            } else {
                app_ui_set_login_tip(ev->text[0] ? ev->text : "登录失败 (ACK=0)", true);
                ui_show_toast(ev->text[0] ? ev->text : "账号或密码错误", true);
            }
            break;

        case UI_EVT_ONLINE_LIST:
            app_ui_update_online_users(ev->users, ev->user_count, g_self_user.account);
            break;

        case UI_EVT_CHAT_MSG: {
            chat_store_append(g_self_user.account, ev->channel, ev->nickname, ev->text, false);
            hal_hw_notify_new_message();

            bool current_chat = strcmp(app_ui_chat_current_channel(), ev->channel) == 0;
            if (current_chat) {
                app_ui_chat_append_message(ev->nickname, ev->text, false);
            }
            if (!current_chat || !app_ui_chat_is_visible()) {
                char toast[128]; /* toast: 当前页面未显示这条消息时的提示 */
                snprintf(toast, sizeof(toast), "新消息 [%s] %s: %.36s",
                         strcmp(ev->channel, "chatroom") == 0 ? "群聊" : "私聊",
                         ev->nickname, ev->text);
                ui_show_toast(toast, false);
            }
            break;
        }

        case UI_EVT_WEATHER_DATA:
            if (ev->weather_generation == g_weather_generation) {
                app_ui_update_weather(&ev->weather);
            }
            break;

        case UI_EVT_AI_REPLY:
            chat_store_append(g_self_user.account, "ai", "AI 助手", ev->text, false);
            if (strcmp(app_ui_chat_current_channel(), "ai") == 0) {
                app_ui_chat_set_loading(false);
                app_ui_chat_append_message("AI 助手", ev->text, false);
            }
            break;

        case UI_EVT_GAME_MSG:
            hal_hw_notify_new_message();
            app_ui_on_game_event(ev);
            break;

        default:
            break;
    }
}

/**
 * @brief  客户端进程主入口，完成子系统初始化、LVGL 主循环调度与优雅资源回收
 * @param  argc  命令行参数个数
 * @param  argv  命令行参数数组（可选：argv[1] 覆盖 UDP 端口，argv[2] 覆盖服务端 IP）
 * @return 0 表示正常退出，非 0 表示初始化失败
 */
int main(int argc, char *argv[])
{
    /* 忽略 SIGPIPE，防止对端异常关闭 TCP 连接时进程被内核直接终止 */
    signal(SIGINT, on_signal);
    signal(SIGTERM, on_signal);
    signal(SIGPIPE, SIG_IGN);

    log_init(LOG_LEVEL_DEBUG, NULL);
    LOG_I("====== RK3568 Smart IM Client 启动 ======");

    app_config_load("client/config.json", &g_cfg);
    snprintf(g_weather_location.city, sizeof(g_weather_location.city), "%s", g_cfg.weather_city);
    g_weather_location.latitude = g_cfg.weather_lat;
    g_weather_location.longitude = g_cfg.weather_lon;
    weather_location_load(&g_weather_location);

    if (argc >= 2) {
        g_cfg.udp_port = (uint16_t)atoi(argv[1]);
    }
    if (argc >= 3) {
        snprintf(g_cfg.server_ip, sizeof(g_cfg.server_ip), "%s", argv[2]);
    }

    hal_hw_init();
    udp_peer_get_local_ip(g_cfg.server_ip, g_local_ip, sizeof(g_local_ip));

    if (!hal_display_init("RK3568 智能桌面通信终端", SCREEN_WIDTH, SCREEN_HEIGHT)) {
        log_close();
        return 1;
    }

    uint32_t splash_started = lv_tick_get();
    lv_obj_t *splash = boot_splash_show();
    font_loader_init("assets/fonts/zh_sans.ttf");
    ui_manager_init(on_ui_event);

    http_service_start(&g_cfg);
    udp_peer_start(g_cfg.udp_port);
    tcp_client_start(g_cfg.server_ip, g_cfg.server_port);

    /* ui_cbs: 注入给 UI 后端的业务回调表，解耦界面展现层与底层通信逻辑 */
    app_ui_callbacks_t ui_cbs = {
        .on_login            = handle_ui_login,
        .on_register         = handle_ui_register,
        .on_logout           = handle_logout,
        .on_refresh_weather  = handle_refresh_weather,
        .on_select_weather_location = handle_select_weather_location,
        .on_update_profile   = handle_update_profile,
        .on_toggle_led       = handle_toggle_led,
        .on_select_session   = handle_select_session,
        .on_send_message     = handle_send_message,
        .on_clear_ai_history = handle_clear_ai_history,
        .on_game_send        = handle_game_send
    };

    app_ui_init(lv_screen_active(), &ui_cbs, &g_cfg, g_local_ip, udp_peer_get_port());
    app_ui_set_weather_location(&g_weather_location);
    app_ui_show_login();

    lv_timer_t *tmr_hw = lv_timer_create(hw_temp_timer_cb, 5000, NULL);              /* tmr_hw: SoC 温度与连接状态定时刷新器 */
    lv_timer_t *tmr_w  = lv_timer_create(weather_auto_timer_cb, 30 * 60 * 1000, NULL); /* tmr_w: 实时天气后台定时刷新器 */
    hw_temp_timer_cb(NULL);
    boot_splash_finish(splash, lv_tick_elaps(splash_started));

    while (g_running) {
        uint32_t wait_ms = lv_timer_handler(); /* wait_ms: 距下一次 LVGL 任务调度的休眠时长（毫秒），上限钳位 16ms 以保证约 60Hz 响应 */
        if (wait_ms > 16) wait_ms = 16;
        hal_sleep_ms(wait_ms);
    }

    LOG_I("客户端正在优雅退出，释放全部线程、媒体进程与硬件资源...");
    lv_timer_delete(tmr_hw);
    lv_timer_delete(tmr_w);
    media_shutdown();
    tcp_client_stop();
    udp_peer_stop();
    http_service_stop();
    ui_manager_deinit();
    font_loader_deinit();
    hal_display_deinit();
    log_close();
    return 0;
}
