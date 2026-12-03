/**
 * @file    view_login.c
 * @brief   客户端登录与注册视图构建及交互事件处理实现
 * @details 包含顶部时钟/温度状态条、悬浮认证卡片、登录/注册模式切换、
 *          密码明密文切换及底部软键盘避让联动逻辑。
 */
#include "view_login.h"

#include <stdio.h>
#include <string.h>

#include "storage/font_loader.h"
#include "ui_anim.h"
#include "ui_manager.h"
#include "ui_pinyin_kb.h"
#include "ui_theme.h"

/* 登录视图运行态控件句柄与交互状态变量 */
static view_login_callbacks_t g_cbs;               /* g_cbs: 业务层认证回调函数表副本 */
static lv_obj_t *g_root        = NULL;             /* g_root: 登录页全屏根容器对象 */
static lv_obj_t *g_top_time    = NULL;             /* g_top_time: 顶部状态栏时间标签 */
static lv_obj_t *g_top_date    = NULL;             /* g_top_date: 顶部状态栏日期标签 */
static lv_obj_t *g_top_cpu     = NULL;             /* g_top_cpu: 顶部状态栏网络图标与 CPU 温度标签 */
static lv_obj_t *g_form_box    = NULL;             /* g_form_box: 中央悬浮登录/注册表单卡片 */
static lv_obj_t *g_conn_dot    = NULL;             /* g_conn_dot: 服务端连接状态指示圆点 */
static lv_obj_t *g_conn_lbl    = NULL;             /* g_conn_lbl: 服务端连接状态文字标签 */
static lv_obj_t *g_ta_account  = NULL;             /* g_ta_account: 账号单行输入框 */
static lv_obj_t *g_ta_password = NULL;             /* g_ta_password: 密码单行输入框 */
static lv_obj_t *g_ta_nickname = NULL;             /* g_ta_nickname: 注册模式专属昵称输入框 */
static lv_obj_t *g_btn_eye     = NULL;             /* g_btn_eye: 密码明文/密文切换透明按钮 */
static lv_obj_t *g_lbl_eye     = NULL;             /* g_lbl_eye: 眼睛图标标签 */
static lv_obj_t *g_btn_submit  = NULL;             /* g_btn_submit: 登录/注册主提交按钮 */
static lv_obj_t *g_lbl_submit  = NULL;             /* g_lbl_submit: 主提交按钮文字标签 */
static lv_obj_t *g_lbl_switch  = NULL;             /* g_lbl_switch: 登录/注册模式切换链接标签 */
static lv_obj_t *g_lbl_tip     = NULL;             /* g_lbl_tip: 表单底部状态与错误提示标签 */
static ui_pinyin_kb_t *g_kb    = NULL;             /* g_kb: 底部默认中文拼音软键盘组件 */
static bool      g_is_reg_mode = false;            /* g_is_reg_mode: 当前表单模式标志（false 登录，true 注册） */
static bool      g_pwd_hidden  = true;             /* g_pwd_hidden: 密码框掩码隐藏标志（true 密文，false 明文） */

/**
 * @brief  根据当前 g_is_reg_mode 刷新昵称框显隐及按钮文案
 */
static void update_mode_ui(bool animate)
{
    lv_obj_set_hidden(g_ta_nickname, !g_is_reg_mode);
    lv_label_set_text(g_lbl_submit, g_is_reg_mode ? "注 册 账 号" : "登 录");
    lv_label_set_text(g_lbl_switch, g_is_reg_mode ? "返回登录" : "注册账号");
    lv_label_set_text(g_lbl_tip, "");
    if (animate) {
        if (g_is_reg_mode) ui_anim_enter(g_ta_nickname, 0, 0, 180);
        ui_anim_enter(g_lbl_submit, 0, 0, 180);
        ui_anim_enter(g_lbl_switch, 0, 0, 180);
    }
}

/**
 * @brief  隐藏底部软键盘并将登录表单恢复居中对齐
 */
void view_login_hide_keyboard(void)
{
    if (g_kb) {
        ui_pinyin_kb_hide(g_kb);
        ui_anim_translate_y(g_form_box, 0, 200);
    }
}

/**
 * @brief  输入框聚焦与点击回调，弹出默认中文拼音软键盘并平滑上移表单卡片避免遮挡
 * @param  e  LVGL 事件对象指针
 */
static void on_ta_event(lv_event_t *e)
{
    lv_event_code_t code = lv_event_get_code(e);
    lv_obj_t *ta = lv_event_get_target(e);
    if (code == LV_EVENT_FOCUSED || code == LV_EVENT_CLICKED) {
        if (g_kb) {
            ui_pinyin_kb_show(g_kb, ta);
            ui_anim_translate_y(g_form_box, -104, 220);
        }
    }
}

/**
 * @brief  软键盘确认或取消事件回调，触发收起键盘
 * @param  e  LVGL 事件对象指针
 */
static void on_kb_event(lv_event_t *e)
{
    lv_event_code_t code = lv_event_get_code(e);
    if (code == LV_EVENT_READY || code == LV_EVENT_CANCEL) {
        view_login_hide_keyboard();
    }
}

/**
 * @brief  点击背景空白区域时收起软键盘
 * @param  e  LVGL 事件对象指针
 */
static void on_bg_clicked(lv_event_t *e)
{
    if (lv_event_get_target(e) == g_root) {
        view_login_hide_keyboard();
    }
}

/**
 * @brief  密码框右侧眼睛按钮点击回调，切换密码明文/密文显示
 * @param  e  LVGL 事件对象指针
 */
static void on_toggle_eye(lv_event_t *e)
{
    (void)e;
    g_pwd_hidden = !g_pwd_hidden;
    lv_textarea_set_password_mode(g_ta_password, g_pwd_hidden);
    lv_label_set_text(g_lbl_eye, g_pwd_hidden ? LV_SYMBOL_EYE_CLOSE : LV_SYMBOL_EYE_OPEN);
}

/**
 * @brief  登录与注册表单模式切换按钮点击回调
 * @param  e  LVGL 事件对象指针
 */
static void on_toggle_mode(lv_event_t *e)
{
    (void)e;
    g_is_reg_mode = !g_is_reg_mode;
    update_mode_ui(true);
}

/**
 * @brief  忘记密码链接点击回调，弹出账号数据存储说明 Toast
 * @param  e  LVGL 事件对象指针
 */
static void on_forgot_pwd(lv_event_t *e)
{
    (void)e;
    ui_show_toast("提示：首次使用请先点「注册账号」，密码存放在服务端 users.dat", false);
}

/**
 * @brief  提交按钮点击回调，完成非空校验后触发登录或注册业务回调
 * @param  e  LVGL 事件对象指针
 */
static void on_submit_clicked(lv_event_t *e)
{
    (void)e;
    view_login_hide_keyboard();

    const char *acc  = lv_textarea_get_text(g_ta_account);  /* acc: 用户输入的账号字符串 */
    const char *pwd  = lv_textarea_get_text(g_ta_password); /* pwd: 用户输入的密码字符串 */
    const char *nick = lv_textarea_get_text(g_ta_nickname); /* nick: 注册模式输入的昵称字符串 */

    if (!acc || acc[0] == '\0' || !pwd || pwd[0] == '\0') {
        view_login_set_tip("请输入账号和密码", true);
        return;
    }

    if (g_is_reg_mode) {
        view_login_set_tip("正在提交注册信息...", false);
        if (g_cbs.on_register) {
            g_cbs.on_register(acc, pwd, (nick && nick[0]) ? nick : acc);
        }
    } else {
        view_login_set_tip("正在鉴权登录...", false);
        if (g_cbs.on_login) {
            g_cbs.on_login(acc, pwd);
        }
    }
}

/**
 * @brief  创建统一样式的圆角单行文本输入框并绑定软键盘联动事件
 * @param  parent       父容器对象指针
 * @param  placeholder  占位提示文本
 * @param  is_pwd       是否为密码输入框（为右侧明暗文图标预留内边距）
 * @return 创建完成的 lv_textarea 控件指针
 */
static lv_obj_t *create_paper_input(lv_obj_t *parent, const char *placeholder, bool is_pwd)
{
    lv_obj_t *ta = lv_textarea_create(parent);
    lv_obj_set_size(ta, 380, 48);
    lv_textarea_set_one_line(ta, true);
    lv_textarea_set_placeholder_text(ta, placeholder);
    lv_textarea_set_password_mode(ta, is_pwd);
    lv_obj_set_style_text_font(ta, font_zh_16(), 0);
    lv_obj_set_style_bg_color(ta, lv_color_hex(UI_COLOR_WHITE), 0);
    lv_obj_set_style_text_color(ta, lv_color_hex(UI_COLOR_INK), 0);
    lv_obj_set_style_border_color(ta, lv_color_hex(UI_COLOR_BORDER_DARK), 0);
    lv_obj_set_style_border_color(ta, lv_color_hex(UI_COLOR_INK), LV_STATE_FOCUSED);
    lv_obj_set_style_border_width(ta, 1, 0);
    lv_obj_set_style_radius(ta, 10, 0);
    lv_obj_set_style_pad_left(ta, 16, 0);
    lv_obj_set_style_pad_right(ta, is_pwd ? 44 : 16, 0);
    lv_obj_add_event_cb(ta, on_ta_event, LV_EVENT_ALL, NULL);
    return ta;
}

/**
 * @brief  主题变更监听回调，刷新主按钮与输入框聚焦态的主题强调色
 */
static void apply_login_theme(void)
{
    const ui_theme_preset_t *t = ui_theme_current();
    if (g_btn_submit) {
        lv_obj_set_style_bg_color(g_btn_submit, lv_color_hex(t->primary), 0);
        lv_obj_set_style_bg_color(g_btn_submit, lv_color_hex(t->primary_press), LV_STATE_PRESSED);
    }
    if (g_ta_account)  lv_obj_set_style_border_color(g_ta_account, lv_color_hex(t->primary), LV_STATE_FOCUSED);
    if (g_ta_password) lv_obj_set_style_border_color(g_ta_password, lv_color_hex(t->primary), LV_STATE_FOCUSED);
    if (g_ta_nickname) lv_obj_set_style_border_color(g_ta_nickname, lv_color_hex(t->primary), LV_STATE_FOCUSED);
    ui_pinyin_kb_apply_theme(g_kb);
}

/**
 * @brief  构建登录/注册全屏界面（含顶部状态栏、表单卡片与软键盘）
 * @param  parent  父容器对象指针
 * @param  cbs     认证业务回调结构体指针
 * @return 登录视图根对象指针
 */
lv_obj_t *view_login_create(lv_obj_t *parent, const view_login_callbacks_t *cbs)
{
    if (cbs) g_cbs = *cbs;

    g_root = lv_obj_create(parent);
    lv_obj_set_size(g_root, LV_PCT(100), LV_PCT(100));
    lv_obj_set_style_bg_color(g_root, lv_color_hex(UI_COLOR_BG), 0);
    lv_obj_set_style_border_width(g_root, 0, 0);
    lv_obj_set_style_pad_all(g_root, 0, 0);
    lv_obj_set_scrollable(g_root, false);
    lv_obj_add_event_cb(g_root, on_bg_clicked, LV_EVENT_CLICKED, NULL);

    /* 顶部状态栏（高度 38px，左侧时间日期，右侧网络与 CPU 温度） */
    lv_obj_t *topbar = lv_obj_create(g_root);
    lv_obj_set_size(topbar, LV_PCT(100), 38);
    lv_obj_align(topbar, LV_ALIGN_TOP_MID, 0, 0);
    lv_obj_set_style_bg_color(topbar, lv_color_hex(UI_COLOR_SIDEBAR), 0);
    lv_obj_set_style_border_color(topbar, lv_color_hex(UI_COLOR_BORDER), 0);
    lv_obj_set_style_border_width(topbar, 2, 0);
    lv_obj_set_style_border_side(topbar, LV_BORDER_SIDE_BOTTOM, 0);
    lv_obj_set_style_radius(topbar, 0, 0);
    lv_obj_set_style_pad_hor(topbar, 20, 0);
    lv_obj_set_flex_flow(topbar, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(topbar, LV_FLEX_ALIGN_SPACE_BETWEEN, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    lv_obj_set_scrollable(topbar, false);

    lv_obj_t *tl = lv_obj_create(topbar); /* tl: 顶部左侧时间与日期组合容器 */
    lv_obj_set_size(tl, LV_SIZE_CONTENT, LV_SIZE_CONTENT);
    lv_obj_set_style_bg_opa(tl, LV_OPA_TRANSP, 0);
    lv_obj_set_style_border_width(tl, 0, 0);
    lv_obj_set_style_pad_all(tl, 0, 0);
    lv_obj_set_flex_flow(tl, LV_FLEX_FLOW_ROW);
    lv_obj_set_style_pad_column(tl, 12, 0);

    g_top_time = lv_label_create(tl);
    lv_label_set_text(g_top_time, "14:26");
    lv_obj_set_style_text_font(g_top_time, font_zh_14(), 0);
    lv_obj_set_style_text_color(g_top_time, lv_color_hex(UI_COLOR_INK), 0);

    g_top_date = lv_label_create(tl);
    lv_label_set_text(g_top_date, "11月26日 周四");
    lv_obj_set_style_text_font(g_top_date, font_zh_14(), 0);
    lv_obj_set_style_text_color(g_top_date, lv_color_hex(UI_COLOR_MUTED), 0);

    g_top_cpu = lv_label_create(topbar);
    lv_label_set_text(g_top_cpu, LV_SYMBOL_WIFI "   CPU --°C");
    lv_obj_set_style_text_font(g_top_cpu, font_zh_14(), 0);
    lv_obj_set_style_text_color(g_top_cpu, lv_color_hex(UI_COLOR_INK), 0);

    /* 中央悬浮白底登录/注册卡片 */
    g_form_box = lv_obj_create(g_root);
    lv_obj_set_size(g_form_box, 444, LV_SIZE_CONTENT);
    lv_obj_align(g_form_box, LV_ALIGN_CENTER, 0, 12);
    ui_style_elevated_card(g_form_box, 18);
    lv_obj_set_style_pad_all(g_form_box, 26, 0);
    lv_obj_set_style_pad_row(g_form_box, 14, 0);
    lv_obj_set_flex_flow(g_form_box, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_flex_align(g_form_box, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    lv_obj_set_scrollable(g_form_box, false);

    lv_obj_t *title = lv_label_create(g_form_box);
    lv_label_set_text(title, "智能桌面终端");
    lv_obj_set_style_text_font(title, font_zh_28(), 0);
    lv_obj_set_style_text_color(title, lv_color_hex(UI_COLOR_INK), 0);

    /* 服务端 TCP 连接状态栏 */
    lv_obj_t *st_row = lv_obj_create(g_form_box);
    lv_obj_set_size(st_row, LV_SIZE_CONTENT, LV_SIZE_CONTENT);
    lv_obj_set_style_bg_opa(st_row, LV_OPA_TRANSP, 0);
    lv_obj_set_style_border_width(st_row, 0, 0);
    lv_obj_set_style_pad_all(st_row, 0, 0);
    lv_obj_set_flex_flow(st_row, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(st_row, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    lv_obj_set_style_pad_column(st_row, 8, 0);

    g_conn_dot = lv_obj_create(st_row);
    lv_obj_set_size(g_conn_dot, 8, 8);
    lv_obj_set_style_radius(g_conn_dot, LV_RADIUS_CIRCLE, 0);
    lv_obj_set_style_bg_color(g_conn_dot, lv_color_hex(UI_COLOR_AMBER), 0);
    lv_obj_set_style_border_width(g_conn_dot, 0, 0);

    g_conn_lbl = lv_label_create(st_row);
    lv_label_set_text(g_conn_lbl, "正在连接服务端...");
    lv_obj_set_style_text_font(g_conn_lbl, font_zh_14(), 0);
    lv_obj_set_style_text_color(g_conn_lbl, lv_color_hex(UI_COLOR_MUTED), 0);

    /* 账号输入框 */
    g_ta_account = create_paper_input(g_form_box, "请输入账号", false);

    /* 密码输入框及其右侧明密文切换容器 */
    lv_obj_t *pwd_wrap = lv_obj_create(g_form_box);
    lv_obj_set_size(pwd_wrap, 380, 48);
    lv_obj_set_style_bg_opa(pwd_wrap, LV_OPA_TRANSP, 0);
    lv_obj_set_style_border_width(pwd_wrap, 0, 0);
    lv_obj_set_style_pad_all(pwd_wrap, 0, 0);
    lv_obj_set_scrollable(pwd_wrap, false);

    g_ta_password = create_paper_input(pwd_wrap, "请输入密码", true);

    g_btn_eye = lv_button_create(pwd_wrap);
    lv_obj_set_size(g_btn_eye, 36, 36);
    lv_obj_align(g_btn_eye, LV_ALIGN_RIGHT_MID, -6, 0);
    lv_obj_set_style_bg_opa(g_btn_eye, LV_OPA_TRANSP, 0);
    lv_obj_set_style_shadow_width(g_btn_eye, 0, 0);
    lv_obj_add_event_cb(g_btn_eye, on_toggle_eye, LV_EVENT_CLICKED, NULL);
    g_lbl_eye = lv_label_create(g_btn_eye);
    lv_label_set_text(g_lbl_eye, LV_SYMBOL_EYE_CLOSE);
    lv_obj_set_style_text_color(g_lbl_eye, lv_color_hex(UI_COLOR_MUTED), 0);
    lv_obj_center(g_lbl_eye);

    /* 仅注册模式下显示的昵称输入框 */
    g_ta_nickname = create_paper_input(g_form_box, "昵称（注册选填）", false);

    /* 主题强调色提交按钮 */
    g_btn_submit = lv_button_create(g_form_box);
    lv_obj_set_size(g_btn_submit, 380, 48);
    lv_obj_set_style_bg_color(g_btn_submit, ui_theme_primary_color(), 0);
    lv_obj_set_style_radius(g_btn_submit, 10, 0);
    lv_obj_set_style_shadow_width(g_btn_submit, 0, 0);
    lv_obj_add_event_cb(g_btn_submit, on_submit_clicked, LV_EVENT_CLICKED, NULL);
    g_lbl_submit = lv_label_create(g_btn_submit);
    lv_obj_set_style_text_font(g_lbl_submit, font_zh_16(), 0);
    lv_obj_set_style_text_color(g_lbl_submit, lv_color_hex(UI_COLOR_WHITE), 0);
    lv_obj_center(g_lbl_submit);

    /* 底部辅助链接栏：模式切换与忘记密码 */
    lv_obj_t *link_row = lv_obj_create(g_form_box);
    lv_obj_set_size(link_row, LV_SIZE_CONTENT, LV_SIZE_CONTENT);
    lv_obj_set_style_bg_opa(link_row, LV_OPA_TRANSP, 0);
    lv_obj_set_style_border_width(link_row, 0, 0);
    lv_obj_set_style_pad_all(link_row, 0, 0);
    lv_obj_set_flex_flow(link_row, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(link_row, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    lv_obj_set_style_pad_column(link_row, 16, 0);

    lv_obj_t *btn_sw = lv_button_create(link_row);
    lv_obj_set_style_bg_opa(btn_sw, LV_OPA_TRANSP, 0);
    lv_obj_set_style_shadow_width(btn_sw, 0, 0);
    lv_obj_set_style_pad_all(btn_sw, 4, 0);
    lv_obj_add_event_cb(btn_sw, on_toggle_mode, LV_EVENT_CLICKED, NULL);
    g_lbl_switch = lv_label_create(btn_sw);
    lv_obj_set_style_text_font(g_lbl_switch, font_zh_14(), 0);
    lv_obj_set_style_text_color(g_lbl_switch, lv_color_hex(UI_COLOR_MUTED), 0);

    lv_obj_t *sep = lv_label_create(link_row);
    lv_label_set_text(sep, "|");
    lv_obj_set_style_text_color(sep, lv_color_hex(UI_COLOR_BORDER_DARK), 0);

    lv_obj_t *btn_fg = lv_button_create(link_row);
    lv_obj_set_style_bg_opa(btn_fg, LV_OPA_TRANSP, 0);
    lv_obj_set_style_shadow_width(btn_fg, 0, 0);
    lv_obj_set_style_pad_all(btn_fg, 4, 0);
    lv_obj_add_event_cb(btn_fg, on_forgot_pwd, LV_EVENT_CLICKED, NULL);
    lv_obj_t *l_fg = lv_label_create(btn_fg);
    lv_label_set_text(l_fg, "忘记密码");
    lv_obj_set_style_text_font(l_fg, font_zh_14(), 0);
    lv_obj_set_style_text_color(l_fg, lv_color_hex(UI_COLOR_MUTED), 0);

    /* 底部状态与错误提示标签 */
    g_lbl_tip = lv_label_create(g_form_box);
    lv_label_set_text(g_lbl_tip, "");
    lv_obj_set_style_text_font(g_lbl_tip, font_zh_14(), 0);
    lv_obj_set_style_text_color(g_lbl_tip, lv_color_hex(UI_COLOR_MUTED), 0);

    /* 底部按需弹出的默认中文拼音软键盘 */
    g_kb = ui_pinyin_kb_create(g_root, on_kb_event, NULL);
    if (g_kb) {
        lv_obj_align(ui_pinyin_kb_get_container(g_kb), LV_ALIGN_BOTTOM_MID, 0, 0);
    }

    update_mode_ui(false);
    apply_login_theme();
    ui_theme_register_listener(apply_login_theme);
    return g_root;
}

/**
 * @brief  更新服务端 TCP 连接状态指示灯与文字描述
 * @param  connected    true 显示在线绿点；false 显示重连琥珀点
 * @param  status_text  状态文字，为 NULL 时回退默认文本
 */
void view_login_set_conn_state(bool connected, const char *status_text)
{
    if (!g_conn_dot || !g_conn_lbl) return;
    lv_obj_set_style_bg_color(g_conn_dot,
                              lv_color_hex(connected ? UI_COLOR_GREEN : UI_COLOR_AMBER), 0);
    lv_label_set_text(g_conn_lbl, status_text ? status_text : (connected ? "已连接服务端" : "连接中..."));
}

/**
 * @brief  设置登录表单底部的反馈提示文案及字体颜色
 * @param  msg       提示文案（为 NULL 时清空）
 * @param  is_error  是否为错误提示样式
 */
void view_login_set_tip(const char *msg, bool is_error)
{
    if (!g_lbl_tip) return;
    lv_label_set_text(g_lbl_tip, msg ? msg : "");
    lv_obj_set_style_text_color(g_lbl_tip,
                                lv_color_hex(is_error ? UI_COLOR_RED : UI_COLOR_INK_SOFT), 0);
}

/**
 * @brief  将表单切回登录模式并预填刚注册的账号
 * @param  account  需回填的账号字符串
 */
void view_login_switch_to_login(const char *account)
{
    g_is_reg_mode = false;
    update_mode_ui(true);
    if (account && account[0] != '\0') {
        lv_textarea_set_text(g_ta_account, account);
    }
    view_login_set_tip("注册成功！请直接点击登录", false);
}

/**
 * @brief  更新登录页顶部状态栏时钟、日期与 SoC 温度显示
 * @param  time_str  时间文本
 * @param  date_str  日期文本
 * @param  temp_c    SoC 温度（单位：摄氏度）
 */
void view_login_update_topbar(const char *time_str, const char *date_str, double temp_c)
{
    if (g_top_time && time_str) lv_label_set_text(g_top_time, time_str);
    if (g_top_date && date_str) lv_label_set_text(g_top_date, date_str);
    if (g_top_cpu) lv_label_set_text_fmt(g_top_cpu, LV_SYMBOL_WIFI "   CPU %.0f°C", temp_c);
}
