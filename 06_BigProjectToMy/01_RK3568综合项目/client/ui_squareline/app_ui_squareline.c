/**
 * @file    app_ui_squareline.c
 * @brief   SquareLine Studio UI 后端桥接适配实现
 * @details 当编译选项启用 -DUI_BACKEND=SQUARELINE 时替换原生 UI 后端，实现 app_ui.h 全部接口；
 *          未检测到导出源码（HAVE_SQUARELINE_GENERATED 未定义）时回退渲染占位引导界面。
 */

#include "ui/app_ui.h"

#include <stdio.h>
#include <string.h>

#include "log.h"
#include "storage/font_loader.h"
#include "ui/ui_manager.h"

#ifdef HAVE_SQUARELINE_GENERATED
#include "ui.h"
#endif

/* SquareLine 桥接层内部状态变量 */
static app_ui_callbacks_t g_cbs;               /* g_cbs: 由主程序注入的业务回调表 */
static char g_cur_channel[32] = "chatroom";    /* g_cur_channel: 当前激活的会话频道标识 */

#ifndef HAVE_SQUARELINE_GENERATED
static lv_obj_t *g_guide_status = NULL;        /* g_guide_status: 占位引导页中的 TCP 连接状态显示标签 */

/**
 * @brief  占位引导页快捷测试按钮点击回调，触发默认账号登录以验证业务链路连通性
 * @param  e  LVGL 按钮点击事件对象
 */
static void on_quick_demo_login(lv_event_t *e)
{
    (void)e;
    if (g_cbs.on_login) {
        g_cbs.on_login("alice", "123456");
    }
}
#endif

/**
 * @brief  初始化 SquareLine UI 后端，加载导出界面或构建占位状态引导页
 * @param  screen    LVGL 根屏幕对象
 * @param  cbs       业务层回调结构体指针
 * @param  cfg       客户端配置结构体指针
 * @param  local_ip  本机局域网 IP 字符串
 * @param  udp_port  本地监听 UDP 端口号
 */
void app_ui_init(lv_obj_t *screen, const app_ui_callbacks_t *cbs,
                 const app_config_t *cfg, const char *local_ip, uint16_t udp_port)
{
    (void)cfg;
    (void)local_ip;
    (void)udp_port;
    if (cbs) g_cbs = *cbs;

#ifdef HAVE_SQUARELINE_GENERATED
    (void)screen;
    /* 调用 SquareLine Studio 导出的标准界面初始化入口，控件事件与动态中文字体可在此后挂接 */
    ui_init();
    LOG_I("[SquareLine UI] 已加载 client/ui_squareline/generated/ui.c");
#else
    /* 未检测到 SquareLine 导出文件时渲染默认状态卡片，保证工程可直接编译运行 */
    lv_obj_set_style_bg_color(screen, lv_color_hex(0xFFFFFF), 0);
    lv_obj_t *card = lv_obj_create(screen); /* card: 居中状态提示卡片容器 */
    lv_obj_set_size(card, 720, 380);
    lv_obj_center(card);
    lv_obj_set_style_bg_color(card, lv_color_hex(0xF6F7F9), 0);
    lv_obj_set_style_border_color(card, lv_color_hex(0x111827), 0);
    lv_obj_set_style_border_width(card, 2, 0);
    lv_obj_set_style_radius(card, 16, 0);
    lv_obj_set_flex_flow(card, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_flex_align(card, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    lv_obj_set_style_pad_all(card, 24, 0);
    lv_obj_set_style_pad_row(card, 16, 0);

    lv_obj_t *t = lv_label_create(card); /* t: 卡片主标题标签 */
    lv_label_set_text(t, "SquareLine Studio UI 后端就绪！");
    lv_obj_set_style_text_font(t, font_zh_28(), 0);
    lv_obj_set_style_text_color(t, lv_color_hex(0x111827), 0);

    lv_obj_t *desc = lv_label_create(card); /* desc: 导出目录与构建方式说明文本标签 */
    lv_label_set_text(desc,
        "当前处于 -DUI_BACKEND=SQUARELINE 编译模式，尚未检测到导出的 ui.h / ui.c。\n"
        "请按照 docs/SQUARELINE_GUIDE.md 将 SquareLine 导出文件放入：\n"
        "client/ui_squareline/generated/\n"
        "然后重新执行 cmake 即可无缝切换为你亲手设计的 UI！");
    lv_obj_set_style_text_font(desc, font_zh_16(), 0);
    lv_obj_set_style_text_color(desc, lv_color_hex(0x374151), 0);
    lv_obj_set_style_text_align(desc, LV_TEXT_ALIGN_CENTER, 0);

    g_guide_status = lv_label_create(card);
    lv_label_set_text(g_guide_status, "后台 TCP / UDP / HTTP / 硬件模块已全部正常工作");
    lv_obj_set_style_text_font(g_guide_status, font_zh_14(), 0);
    lv_obj_set_style_text_color(g_guide_status, lv_color_hex(0x6B7280), 0);

    lv_obj_t *btn = lv_button_create(card); /* btn: 后端登录回调联调按钮 */
    lv_obj_set_size(btn, 220, 44);
    lv_obj_set_style_bg_color(btn, lv_color_hex(0x111827), 0);
    lv_obj_add_event_cb(btn, on_quick_demo_login, LV_EVENT_CLICKED, NULL);
    lv_obj_t *bl = lv_label_create(btn);
    lv_label_set_text(bl, "测试绑定后端登录回调");
    lv_obj_set_style_text_font(bl, font_zh_16(), 0);
    lv_obj_center(bl);
#endif
}

/**
 * @brief  切换显示登录页面（SquareLine 适配桩实现）
 */
void app_ui_show_login(void) {}

/**
 * @brief  登录成功后切换显示主框架页面
 */
void app_ui_show_shell(void) { ui_show_toast("SquareLine 后端收到登录成功事件！", false); }

/**
 * @brief  切换主框架功能标签页（SquareLine 适配桩实现）
 * @param  tab  目标标签页枚举值
 */
void app_ui_switch_tab(app_tab_t tab) { (void)tab; }

/**
 * @brief  更新服务端 TCP 连接状态显示
 * @param  connected    true 表示已连接，false 表示断开或重连中
 * @param  status_text  连接状态补充说明文本
 */
void app_ui_set_conn_state(bool connected, const char *status_text)
{
#ifndef HAVE_SQUARELINE_GENERATED
    if (g_guide_status) {
        lv_label_set_text_fmt(g_guide_status, "TCP 状态: %s (%s)",
                              connected ? "已连接" : "重连中",
                              status_text ? status_text : "");
    }
#else
    (void)connected; (void)status_text;
#endif
}

/**
 * @brief  在界面展示登录/注册反馈提示消息
 * @param  msg       提示文案
 * @param  is_error  true 为错误样式，false 为常规提示样式
 */
void app_ui_set_login_tip(const char *msg, bool is_error) { ui_show_toast(msg, is_error); }

/**
 * @brief  切换回登录表单并预填账号（SquareLine 适配桩实现）
 * @param  account  待回填的用户账号字符串
 */
void app_ui_switch_to_login_form(const char *account) { (void)account; }

/**
 * @brief  刷新当前登录用户资料展示（SquareLine 适配桩实现）
 * @param  self  当前用户信息结构体指针
 */
void app_ui_set_self_user(const user_info_t *self) { (void)self; }

/**
 * @brief  更新实时天气数据显示（SquareLine 适配桩实现）
 * @param  info  天气信息结构体指针
 */
void app_ui_update_weather(const weather_info_t *info) { (void)info; }
void app_ui_set_weather_location(const weather_location_t *location) { (void)location; }

/**
 * @brief  更新板载硬件温度与网络状态显示（SquareLine 适配桩实现）
 * @param  soc_temp_c  SoC 当前摄氏温度
 * @param  tcp_online  TCP 在线标志
 * @param  local_ip    本机 IPv4 地址字符串
 * @param  udp_port    本地 UDP 端口号
 */
void app_ui_update_hw(double soc_temp_c, bool tcp_online, const char *local_ip, uint16_t udp_port)
{
    (void)soc_temp_c; (void)tcp_online; (void)local_ip; (void)udp_port;
}

/**
 * @brief  刷新在线用户列表展示（SquareLine 适配桩实现）
 * @param  users         在线用户数组指针
 * @param  count         在线用户数量
 * @param  self_account  本端用户账号字符串
 */
void app_ui_update_online_users(const user_info_t *users, int count, const char *self_account)
{
    (void)users; (void)count; (void)self_account;
}

/**
 * @brief  打开指定类型的聊天会话视图（SquareLine 适配桩实现）
 * @param  type  会话类型枚举值
 * @param  peer  私聊对端用户信息指针（非私聊可为 NULL）
 */
void app_ui_open_chat_session(session_type_t type, const user_info_t *peer)
{
    (void)type; (void)peer;
}

/**
 * @brief  清空当前聊天会话消息列表（SquareLine 适配桩实现）
 */
void app_ui_chat_clear_messages(void) {}

/**
 * @brief  向当前聊天会话追加一条消息气泡（SquareLine 适配桩实现）
 * @param  sender_name  发送者显示名称
 * @param  content      消息文本内容
 * @param  is_self      是否为本端发出消息
 */
void app_ui_chat_append_message(const char *sender_name, const char *content, bool is_self)
{
    (void)sender_name; (void)content; (void)is_self;
}

/**
 * @brief  设置聊天界面 AI 回复等待状态指示（SquareLine 适配桩实现）
 * @param  loading  true 显示加载状态，false 隐藏加载状态
 */
void app_ui_chat_set_loading(bool loading) { (void)loading; }

/**
 * @brief  获取当前选中的会话频道标识
 * @return 当前会话频道只读字符串
 */
const char *app_ui_chat_current_channel(void) { return g_cur_channel; }

bool app_ui_chat_is_visible(void) { return false; }

/**
 * @brief  处理远端下发的五子棋联机游戏事件（SquareLine 适配桩实现）
 * @param  ev  游戏事件结构体指针
 */
void app_ui_on_game_event(const ui_event_t *ev) { (void)ev; }
