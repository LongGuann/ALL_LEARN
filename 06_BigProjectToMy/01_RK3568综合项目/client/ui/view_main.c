/**
 * @file    view_main.c
 * @brief   客户端主工作台视图与设置页实现（原生 LVGL 后端）
 * @details 负责 1024x600 主工作台外壳（顶栏、左侧导航栏与右侧多页面堆栈）、
 *          首页仪表盘、设置页（主题换肤、硬件提醒开关、个人资料与本地头像导入弹窗）
 *          的构建与生命周期调度，并实现 app_ui.h 统一对外接口。
 *          所有 LVGL 控件操作均在 UI 主线程上下文执行。
 */

#include "app_ui.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#include "avatar_assets.h"
#include "hal/hal_hw.h"
#include "storage/font_loader.h"
#include "ui_anim.h"
#include "ui_manager.h"
#include "ui_pinyin_kb.h"
#include "ui_theme.h"
#include "view_chat.h"
#include "view_games.h"
#include "view_login.h"
#include "view_media.h"

/* 左侧主导航栏页签总数（首页/聊天/AI/游戏/音乐/视频/设置） */
#define NAV_ITEM_CNT 7

/* 模块运行态上下文与业务配置 */
static app_ui_callbacks_t g_cbs;                      /* g_cbs: 上层业务层注册的 UI 事件回调集合 */
static app_config_t       g_cfg;                      /* g_cfg: 客户端运行配置副本（服务器地址与端口等） */
static user_info_t        g_self_user;                /* g_self_user: 当前已登录用户的本地资料快照 */
static char               g_local_ip[32] = "127.0.0.1"; /* g_local_ip: 本机有效网络 IPv4 字符串 */
static uint16_t           g_udp_port     = 9001;      /* g_udp_port: 本地 UDP 通信绑定端口 */
static double             g_last_temp    = 45.0;      /* g_last_temp: 最近一次采集到的 SoC 温度，单位摄氏度 */
static app_tab_t          g_cur_tab      = APP_TAB_HOME; /* g_cur_tab: 当前激活的主导航页签枚举值 */
static bool               g_tab_inited   = false;     /* g_tab_inited: 首次初始化切换标记（首帧无动画） */
static bool               g_shell_active = false;

/* 主工作台外壳与公共框架控件句柄 */
static lv_obj_t *g_login_root  = NULL;
static lv_obj_t *g_shell_root  = NULL; /* g_shell_root: 登录后主工作台根容器（含顶栏、侧栏与内容区） */
static lv_obj_t *g_top_time    = NULL; /* g_top_time: 顶栏实时时间标签（HH:MM） */
static lv_obj_t *g_top_date    = NULL; /* g_top_date: 顶栏实时日期与星期标签 */
static lv_obj_t *g_top_cpu     = NULL; /* g_top_cpu: 顶栏右侧网络图标与 CPU 实时温度标签 */
static lv_obj_t *g_side_ava    = NULL; /* g_side_ava: 左侧导航栏顶部当前用户头像控件 */

/* 左侧导航栏按钮句柄数组（下标与 app_tab_t 一一对应） */
static lv_obj_t *g_nav_btns[NAV_ITEM_CNT]; /* g_nav_btns: 左侧 7 个主导航切换按钮对象数组 */

/* 右侧内容堆栈的 6 个实际面板容器（APP_TAB_AI 复用 g_pane_chat 并自动切至 AI 会话） */
static lv_obj_t *g_pane_home     = NULL; /* g_pane_home: 首页仪表盘面板容器 */
static lv_obj_t *g_pane_chat     = NULL; /* g_pane_chat: 聊天与 AI 助手共用的双栏面板容器 */
static lv_obj_t *g_pane_games    = NULL; /* g_pane_games: 游戏中心面板容器 */
static lv_obj_t *g_pane_music    = NULL; /* g_pane_music: 本地音乐播放面板容器 */
static lv_obj_t *g_pane_video    = NULL; /* g_pane_video: 本地视频播放面板容器 */
static lv_obj_t *g_pane_settings = NULL; /* g_pane_settings: 系统设置面板容器 */

/* 首页仪表盘动态数据控件句柄 */
static lv_obj_t *g_home_clock    = NULL; /* g_home_clock: 首页大号电子时钟标签（HH:MM） */
static lv_obj_t *g_home_date     = NULL; /* g_home_date: 首页日期与星期副标题标签 */
static lv_obj_t *g_home_w_icon   = NULL; /* g_home_w_icon: 首页天气卡片左侧图标框容器 */
static lv_obj_t *g_home_w_temp   = NULL; /* g_home_w_temp: 首页天气实时气温标签 */
static lv_obj_t *g_home_w_desc   = NULL; /* g_home_w_desc: 首页天气城市与天气状况描述标签 */
static lv_obj_t *g_home_w_meta   = NULL; /* g_home_w_meta: 首页天气湿度与风速附加信息标签 */
static lv_obj_t *g_home_w_badge  = NULL;
static lv_obj_t *g_home_cpu_lbl  = NULL; /* g_home_cpu_lbl: 首页 RK3568 CPU 温度读数标签 */
static lv_obj_t *g_home_net_st   = NULL; /* g_home_net_st: 首页 TCP 连接状态标签 */
static lv_obj_t *g_home_net_ip   = NULL; /* g_home_net_ip: 首页本机 IP 地址展示标签 */
static lv_obj_t *g_home_online_t = NULL; /* g_home_online_t: 首页在线联系人标题及人数统计标签 */
static lv_obj_t *g_home_ava_row  = NULL; /* g_home_ava_row: 首页在线联系人头像缩略排容器 */

/* 设置页、动态主题与个人资料编辑弹窗控件句柄 */
static lv_obj_t *g_set_prof_sub  = NULL; /* g_set_prof_sub: 设置页个人资料卡片副标题（昵称与签名） */
static lv_obj_t *g_set_ava_box   = NULL; /* g_set_ava_box: 设置页个人资料卡片中的当前头像预览控件 */
static lv_obj_t *g_set_srv_val   = NULL; /* g_set_srv_val: 设置页服务器 TCP/UDP 地址状态文本标签 */
static lv_obj_t *g_set_ai_val    = NULL; /* g_set_ai_val: 设置页 AI 服务状态文本标签 */
static lv_obj_t *g_set_w_val     = NULL; /* g_set_w_val: 设置页天气服务状态文本标签 */
static lv_obj_t *g_set_led_sw    = NULL; /* g_set_led_sw: 设置页 LED 与蜂鸣器消息提醒开关控件 */
static lv_obj_t *g_theme_cur_lbl = NULL; /* g_theme_cur_lbl: 设置页当前已选主题名称指示标签 */
static lv_obj_t *g_theme_btns[UI_THEME_COUNT]; /* g_theme_btns: 主题配色切换按钮句柄数组 */
static lv_obj_t *g_prof_modal    = NULL; /* g_prof_modal: 个人资料编辑模态弹窗遮罩根容器 */
static lv_obj_t *g_prof_dlg      = NULL; /* g_prof_dlg: 个人资料编辑居中对话框卡片（用于浮入/淡出动效） */
static lv_obj_t *g_prof_save_btn = NULL; /* g_prof_save_btn: 个人资料编辑弹窗“保存并同步”按钮 */
static lv_obj_t *g_ta_sig        = NULL; /* g_ta_sig: 个人资料编辑弹窗个性签名单行文本输入框 */
static lv_obj_t *g_ava_pick[AVATAR_IMG_COUNT];     /* g_ava_pick: 个人资料弹窗中各头像槽位可选容器 */
static lv_obj_t *g_ava_pick_box[AVATAR_IMG_COUNT]; /* g_ava_pick_box: 各头像槽位内的位图预览控件 */
static lv_obj_t *g_ava_pick_lbl[AVATAR_IMG_COUNT]; /* g_ava_pick_lbl: 各头像槽位下方的名称标签 */
static uint8_t   g_pick_ava      = 0;    /* g_pick_ava: 弹窗中当前待选中的头像槽位索引（0 ~ AVATAR_IMG_COUNT-1） */

static const weather_location_t g_weather_cities[] = {
    {"北京", 39.9042, 116.4074}, {"上海", 31.2304, 121.4737},
    {"广州", 23.1291, 113.2644}, {"深圳", 22.5431, 114.0579},
    {"成都", 30.5728, 104.0668}, {"杭州", 30.2741, 120.1551},
    {"东莞", 23.0207, 113.7518}, {"佛山", 23.0218, 113.1214},
    {"惠州", 23.1115, 114.4152}, {"珠海", 22.2707, 113.5767},
    {"重庆", 29.5630, 106.5516}, {"武汉", 30.5928, 114.3055},
    {"天津", 39.0842, 117.2010}, {"南京", 32.0603, 118.7969},
    {"西安", 34.3416, 108.9398}, {"长沙", 28.2282, 112.9388},
    {"福州", 26.0745, 119.2965}, {"厦门", 24.4798, 118.0894},
    {"南宁", 22.8170, 108.3665}, {"海口", 20.0440, 110.1983},
    {"昆明", 24.8801, 102.8332}, {"贵阳", 26.6470, 106.6302},
    {"南昌", 28.6829, 115.8579}, {"合肥", 31.8206, 117.2272},
    {"郑州", 34.7466, 113.6254}, {"济南", 36.6512, 117.1201},
    {"石家庄", 38.0428, 114.5149}, {"太原", 37.8706, 112.5489},
    {"沈阳", 41.8057, 123.4315}, {"长春", 43.8171, 125.3235},
    {"哈尔滨", 45.8038, 126.5349}, {"呼和浩特", 40.8426, 111.7492},
    {"兰州", 36.0611, 103.8343}, {"西宁", 36.6171, 101.7782},
    {"银川", 38.4872, 106.2309}, {"乌鲁木齐", 43.8256, 87.6168},
    {"拉萨", 29.6520, 91.1721}, {"香港", 22.3193, 114.1694},
    {"澳门", 22.1987, 113.5439}, {"台北", 25.0330, 121.5654}
};
enum { WEATHER_CITY_COUNT = sizeof(g_weather_cities) / sizeof(g_weather_cities[0]) };
static weather_location_t g_weather_default;
static weather_location_t g_weather_selected;
static lv_obj_t *g_weather_modal;
static lv_obj_t *g_weather_dialog;
static lv_obj_t *g_weather_current;
static lv_obj_t *g_weather_buttons[WEATHER_CITY_COUNT + 1];
static void hide_weather_picker(void);

/* 本地图片上传弹窗控件句柄与目录扫描结果缓存 */
static lv_obj_t          *g_upload_modal      = NULL; /* g_upload_modal: 本地图片上传模态弹窗遮罩根容器 */
static lv_obj_t          *g_upload_dlg        = NULL; /* g_upload_dlg: 本地图片上传居中对话框卡片（用于浮入/淡出动效） */
static lv_obj_t          *g_upload_dir_lbl    = NULL; /* g_upload_dir_lbl: 当前扫描目录路径与匹配数量提示标签 */
static lv_obj_t          *g_upload_list       = NULL; /* g_upload_list: 扫描到的图片文件滚动列表容器 */
static lv_obj_t          *g_upload_path_ta    = NULL; /* g_upload_path_ta: 手动输入本地图片路径的文本框 */
static lv_obj_t          *g_upload_import_btn = NULL; /* g_upload_import_btn: 按手动输入路径执行导入的按钮 */
static ui_pinyin_kb_t    *g_modal_kb          = NULL; /* g_modal_kb: 模态弹窗共享的默认中文拼音软键盘 */
static avatar_file_item_t g_scan_items[AVATAR_SCAN_MAX]; /* g_scan_items: 当前目录下扫描得到的图片条目数组 */
static int                g_scan_cnt          = 0;    /* g_scan_cnt: g_scan_items 中有效图片条目数量 */
static char               g_cur_scan_dir[160] = "assets/avatars"; /* g_cur_scan_dir: 最近一次扫描的目录路径 */

/**
 * @brief  创建标准白底悬浮卡片容器
 * @param  parent  父级 LVGL 容器对象
 * @param  radius  卡片圆角半径（像素）
 * @return 创建完成的卡片 LVGL 对象指针
 */
static lv_obj_t *create_paper_card(lv_obj_t *parent, int radius)
{
    lv_obj_t *c = lv_obj_create(parent);
    ui_style_elevated_card(c, radius);
    lv_obj_set_scrollable(c, false);
    return c;
}

/**
 * @brief  1 秒周期定时器回调，同步刷新顶栏、首页、登录页时钟日期及媒体播放进度
 * @param  tmr  LVGL 定时器句柄（初始化手动触发时可能为 NULL）
 */
static void clock_and_media_timer_cb(lv_timer_t *tmr)
{
    (void)tmr;
    static const char *wdays[] = { "周日", "周一", "周二", "周三", "周四", "周五", "周六" };
    time_t now = time(NULL);    /* now: 当前系统 Unix 时间戳 */
    struct tm tmv;              /* tmv: 本地时区分解时间结构 */
    localtime_r(&now, &tmv);

    char tbuf[16], dbuf[32];    /* tbuf/dbuf: 格式化后的时分字符串与月日星期字符串 */
    snprintf(tbuf, sizeof(tbuf), "%02d:%02d", tmv.tm_hour, tmv.tm_min);
    snprintf(dbuf, sizeof(dbuf), "%d月%d日 %s", tmv.tm_mon + 1, tmv.tm_mday, wdays[tmv.tm_wday % 7]);

    if (g_top_time) lv_label_set_text(g_top_time, tbuf);
    if (g_top_date) lv_label_set_text(g_top_date, dbuf);
    if (g_home_clock) lv_label_set_text(g_home_clock, tbuf);
    if (g_home_date)  lv_label_set_text(g_home_date, dbuf);
    view_login_update_topbar(tbuf, dbuf, g_last_temp);

    view_media_tick();
}

/* ==================== 主导航切换与首页快捷入口 ==================== */

/**
 * @brief  根据当前激活页签与主题配色刷新左侧导航栏按钮样式
 * @param  active  当前选中的主导航页签枚举值
 */
static void update_nav_styles(app_tab_t active)
{
    const ui_theme_preset_t *th = ui_theme_current(); /* th: 当前生效的主题配色预设 */
    for (int i = 0; i < NAV_ITEM_CNT; i++) {
        if (!g_nav_btns[i]) continue;
        bool sel = ((app_tab_t)i == active); /* sel: 当前导航按钮是否处于激活状态 */
        lv_obj_set_style_bg_color(g_nav_btns[i], lv_color_hex(sel ? th->primary : UI_COLOR_SIDEBAR), 0);
        lv_obj_set_style_bg_color(g_nav_btns[i], lv_color_hex(sel ? th->primary_press : UI_COLOR_SURFACE_SEL), LV_STATE_PRESSED);
        lv_obj_set_style_border_color(g_nav_btns[i], lv_color_hex(sel ? th->primary : UI_COLOR_BORDER), 0);
        lv_obj_set_style_border_width(g_nav_btns[i], sel ? 0 : 1, 0);
        lv_obj_t *lbl = lv_obj_get_child(g_nav_btns[i], 0);
        if (lbl) {
            lv_obj_set_style_text_color(lbl, lv_color_hex(sel ? UI_COLOR_WHITE : UI_COLOR_INK), 0);
        }
    }
}

static lv_obj_t *pane_for_tab(app_tab_t tab)
{
    switch (tab) {
        case APP_TAB_HOME:     return g_pane_home;
        case APP_TAB_CHAT:
        case APP_TAB_AI:       return g_pane_chat;
        case APP_TAB_GAMES:    return g_pane_games;
        case APP_TAB_MUSIC:    return g_pane_music;
        case APP_TAB_VIDEO:    return g_pane_video;
        case APP_TAB_SETTINGS: return g_pane_settings;
        default:               return g_pane_home;
    }
}

/**
 * @brief  按导航顺序滑动切换功能页，退场期间保持导航可操作
 * @param  tab  目标页签枚举值（APP_TAB_HOME ~ APP_TAB_SETTINGS）
 */
void app_ui_switch_tab(app_tab_t tab)
{
    /* 先释放离开页面时仍在活动的资源与浮层。 */
    if (g_cur_tab == APP_TAB_GAMES && tab != APP_TAB_GAMES) view_games_on_leave();
    if (g_cur_tab == APP_TAB_MUSIC && tab != APP_TAB_MUSIC) view_music_hide_lyrics();
    if (g_cur_tab == APP_TAB_VIDEO && tab != APP_TAB_VIDEO) view_video_on_leave();
    if (tab != g_cur_tab && (g_cur_tab == APP_TAB_HOME || g_cur_tab == APP_TAB_SETTINGS)) {
        hide_weather_picker();
    }

    app_tab_t prev_tab  = g_cur_tab;
    lv_obj_t *old_pane  = pane_for_tab(prev_tab);
    lv_obj_t *new_pane  = pane_for_tab(tab);
    g_cur_tab = tab;
    update_nav_styles(tab);

    if (!g_tab_inited || old_pane != new_pane) {
        lv_obj_t *all_panes[] = {
            g_pane_home, g_pane_chat, g_pane_games,
            g_pane_music, g_pane_video, g_pane_settings
        };
        for (size_t i = 0; i < sizeof(all_panes) / sizeof(all_panes[0]); i++) {
            lv_obj_t *pane = all_panes[i];
            if (pane && pane != new_pane && (!g_tab_inited || pane != old_pane)) {
                ui_anim_cancel(pane);
                lv_obj_set_hidden(pane, true);
            }
        }
    }

    if (!g_tab_inited) {
        g_tab_inited = true;
        if (new_pane) {
            ui_anim_cancel(new_pane);
            lv_obj_set_hidden(new_pane, false);
        }
    } else if (old_pane != new_pane) {
        int32_t dy = (tab > prev_tab) ? 36 : -36;
        ui_anim_switch_pane(old_pane, new_pane, 0, dy, 190);
    } else if (new_pane && lv_obj_is_hidden(new_pane)) {
        ui_anim_slide_show(new_pane, 0, 24, 180);
    }

    if (tab == APP_TAB_AI) {
        view_chat_open_session(SESSION_AI, NULL);
        if (g_cbs.on_select_session) g_cbs.on_select_session("ai", SESSION_AI, NULL);
    } else if (tab == APP_TAB_CHAT) {
        view_chat_resume_regular_session();
    }
}

/**
 * @brief  左侧导航按钮点击事件回调，解析目标页签并执行切换
 * @param  e  LVGL 点击事件对象（user_data 携带 app_tab_t 枚举值）
 */
static void on_nav_clicked(lv_event_t *e)
{
    app_tab_t tab = (app_tab_t)(intptr_t)lv_event_get_user_data(e);
    app_ui_switch_tab(tab);
}

/**
 * @brief  首页天气卡片点击回调，触发实时天气刷新请求
 * @param  e  LVGL 点击事件对象
 */
static void on_home_weather_clicked(lv_event_t *e)
{
    (void)e;
    if (g_cbs.on_refresh_weather) g_cbs.on_refresh_weather();
}

static bool weather_locations_match(const weather_location_t *a, const weather_location_t *b)
{
    return strcmp(a->city, b->city) == 0 && a->latitude == b->latitude && a->longitude == b->longitude;
}

static void on_weather_picker_close(lv_event_t *e)
{
    (void)e;
    ui_anim_modal_hide(g_weather_modal, g_weather_dialog, 160);
}

static void hide_weather_picker(void)
{
    if (!g_weather_modal) return;
    ui_anim_cancel(g_weather_modal);
    ui_anim_cancel(g_weather_dialog);
    lv_obj_set_hidden(g_weather_modal, true);
}

static void on_weather_city_pick(lv_event_t *e)
{
    const weather_location_t *city = lv_event_get_user_data(e);
    on_weather_picker_close(e);
    if (g_cbs.on_select_weather_location) g_cbs.on_select_weather_location(city);
}

static void on_weather_picker_open(lv_event_t *e)
{
    (void)e;
    if (!g_weather_modal) return;

    lv_label_set_text_fmt(g_weather_current, "当前城市  %s", g_weather_selected.city);
    for (int i = 0; i <= WEATHER_CITY_COUNT; i++) {
        lv_obj_t *button = g_weather_buttons[i];
        if (!button) continue;
        const weather_location_t *city = i == WEATHER_CITY_COUNT ? &g_weather_default : &g_weather_cities[i];
        bool selected = weather_locations_match(city, &g_weather_selected);
        lv_obj_set_style_bg_color(button, lv_color_hex(selected ? ui_theme_current()->soft_bg : UI_COLOR_WHITE), 0);
        lv_obj_set_style_border_color(button, lv_color_hex(selected ? ui_theme_current()->primary : UI_COLOR_BORDER), 0);
    }

    ui_anim_modal_show(g_weather_modal, g_weather_dialog, 210);
}

static lv_obj_t *create_weather_button(lv_obj_t *parent, const char *label,
                                       lv_event_cb_t cb, const weather_location_t *city)
{
    lv_obj_t *button = lv_button_create(parent);
    lv_obj_set_style_bg_color(button, lv_color_hex(UI_COLOR_WHITE), 0);
    lv_obj_set_style_bg_color(button, lv_color_hex(UI_COLOR_SURFACE_SEL), LV_STATE_PRESSED);
    lv_obj_set_style_border_color(button, lv_color_hex(UI_COLOR_BORDER), 0);
    lv_obj_set_style_border_width(button, 1, 0);
    lv_obj_set_style_radius(button, 9, 0);
    lv_obj_set_style_shadow_width(button, 0, 0);
    lv_obj_add_event_cb(button, cb, LV_EVENT_CLICKED, (void *)city);

    lv_obj_t *text = lv_label_create(button);
    lv_label_set_text(text, label);
    lv_obj_set_style_text_font(text, font_zh_16(), 0);
    lv_obj_set_style_text_color(text, lv_color_hex(UI_COLOR_INK), 0);
    lv_obj_center(text);
    return button;
}

static void build_weather_picker(void)
{
    g_weather_modal = lv_obj_create(lv_layer_top());
    lv_obj_set_size(g_weather_modal, LV_PCT(100), LV_PCT(100));
    lv_obj_set_style_bg_color(g_weather_modal, lv_color_hex(0x0F172A), 0);
    lv_obj_set_style_bg_opa(g_weather_modal, LV_OPA_50, 0);
    lv_obj_set_style_border_width(g_weather_modal, 0, 0);
    lv_obj_set_scrollable(g_weather_modal, false);
    lv_obj_set_hidden(g_weather_modal, true);
    lv_obj_add_event_cb(g_weather_modal, on_weather_picker_close, LV_EVENT_CLICKED, NULL);

    lv_obj_t *dialog = create_paper_card(g_weather_modal, 18);
    g_weather_dialog = dialog;
    lv_obj_set_size(dialog, 652, LV_SIZE_CONTENT);
    lv_obj_set_style_pad_all(dialog, 22, 0);
    lv_obj_set_style_pad_row(dialog, 16, 0);
    lv_obj_set_flex_flow(dialog, LV_FLEX_FLOW_COLUMN);
    lv_obj_center(dialog);

    lv_obj_t *header = lv_obj_create(dialog);
    lv_obj_remove_style_all(header);
    lv_obj_set_size(header, LV_PCT(100), 50);
    lv_obj_set_scrollable(header, false);

    lv_obj_t *title = lv_label_create(header);
    lv_label_set_text(title, "选择天气城市");
    lv_obj_set_style_text_font(title, font_zh_28(), 0);
    lv_obj_set_style_text_color(title, lv_color_hex(UI_COLOR_INK), 0);
    lv_obj_align(title, LV_ALIGN_TOP_LEFT, 0, 0);

    g_weather_current = lv_label_create(header);
    lv_obj_set_style_text_font(g_weather_current, font_zh_14(), 0);
    lv_obj_set_style_text_color(g_weather_current, lv_color_hex(UI_COLOR_MUTED), 0);
    lv_obj_align(g_weather_current, LV_ALIGN_BOTTOM_LEFT, 0, 0);

    lv_obj_t *close = create_weather_button(header, "关闭", on_weather_picker_close, NULL);
    lv_obj_set_size(close, 84, 44);
    lv_obj_align(close, LV_ALIGN_RIGHT_MID, 0, 0);

    enum { COLS = 6, ROWS = (WEATHER_CITY_COUNT + COLS) / COLS };
    static int32_t cols[COLS + 1], rows[ROWS + 1];
    for (int i = 0; i < COLS; i++) cols[i] = LV_GRID_FR(1);
    for (int i = 0; i < ROWS; i++) rows[i] = 44;
    cols[COLS] = LV_GRID_TEMPLATE_LAST;
    rows[ROWS] = LV_GRID_TEMPLATE_LAST;

    lv_obj_t *grid = lv_obj_create(dialog);
    lv_obj_remove_style_all(grid);
    lv_obj_set_size(grid, LV_PCT(100), LV_SIZE_CONTENT);
    lv_obj_set_style_pad_row(grid, 8, 0);
    lv_obj_set_style_pad_column(grid, 8, 0);
    lv_obj_set_scrollable(grid, false);
    lv_obj_set_grid_dsc_array(grid, cols, rows);

    snprintf(g_weather_default.city, sizeof(g_weather_default.city), "%s", g_cfg.weather_city);
    g_weather_default.latitude = g_cfg.weather_lat;
    g_weather_default.longitude = g_cfg.weather_lon;
    bool has_default = false;
    for (int i = 0; i < WEATHER_CITY_COUNT; i++) {
        if (weather_locations_match(&g_weather_cities[i], &g_weather_default)) has_default = true;
    }

    int count = WEATHER_CITY_COUNT + (has_default ? 0 : 1);
    for (int i = 0; i < count; i++) {
        const weather_location_t *city = i == WEATHER_CITY_COUNT ? &g_weather_default : &g_weather_cities[i];
        const char *label = i == WEATHER_CITY_COUNT ? "配置默认" : city->city;
        lv_obj_t *button = create_weather_button(grid, label, on_weather_city_pick, city);
        lv_obj_set_grid_cell(button, LV_GRID_ALIGN_STRETCH, i % COLS, 1,
                            LV_GRID_ALIGN_STRETCH, i / COLS, 1);
        g_weather_buttons[i] = button;
    }
}

/**
 * @brief  首页公共聊天室快捷入口点击回调，切换至聊天页并打开群聊会话
 * @param  e  LVGL 点击事件对象
 */
static void on_home_chatroom_clicked(lv_event_t *e)
{
    (void)e;
    app_ui_switch_tab(APP_TAB_CHAT);
    view_chat_open_session(SESSION_CHATROOM, NULL);
    if (g_cbs.on_select_session) g_cbs.on_select_session("chatroom", SESSION_CHATROOM, NULL);
}

/**
 * @brief  首页 AI 智能助手快捷入口点击回调
 * @param  e  LVGL 点击事件对象
 */
static void on_home_ai_clicked(lv_event_t *e)    { (void)e; app_ui_switch_tab(APP_TAB_AI); }

/**
 * @brief  首页在线联系人卡片点击回调，跳转至聊天联系人页面
 * @param  e  LVGL 点击事件对象
 */
static void on_home_contacts_clicked(lv_event_t *e) { (void)e; app_ui_switch_tab(APP_TAB_CHAT); }

/**
 * @brief  首页媒体栏音乐快捷按钮点击回调
 * @param  e  LVGL 点击事件对象
 */
static void on_home_music_clicked(lv_event_t *e) { (void)e; app_ui_switch_tab(APP_TAB_MUSIC); }

/**
 * @brief  首页媒体栏视频快捷按钮点击回调
 * @param  e  LVGL 点击事件对象
 */
static void on_home_video_clicked(lv_event_t *e) { (void)e; app_ui_switch_tab(APP_TAB_VIDEO); }

/* ==================== 设置页、主题切换与资料弹窗逻辑 ==================== */

/**
 * @brief  刷新个人资料弹窗内所有头像槽位的选中高亮边框与背景
 */
static void refresh_ava_pick_ui(void)
{
    const ui_theme_preset_t *th = ui_theme_current();
    for (int i = 0; i < AVATAR_IMG_COUNT; i++) {
        if (!g_ava_pick[i]) continue;
        bool sel = (i == g_pick_ava);
        lv_obj_set_style_bg_color(g_ava_pick[i], lv_color_hex(sel ? th->soft_bg : UI_COLOR_WHITE), 0);
        lv_obj_set_style_border_width(g_ava_pick[i], sel ? 2 : 1, 0);
        lv_obj_set_style_border_color(g_ava_pick[i], lv_color_hex(sel ? th->primary : UI_COLOR_BORDER), 0);
    }
}

/**
 * @brief  刷新设置页主题配色按钮组的选中态与当前主题名称标签
 */
static void refresh_theme_pick_ui(void)
{
    int cur_id = ui_theme_get_id();                   /* cur_id: 当前激活的主题索引 */
    const ui_theme_preset_t *cur = ui_theme_current();
    if (g_theme_cur_lbl) {
        lv_label_set_text_fmt(g_theme_cur_lbl, "当前：%s", cur->name);
        lv_obj_set_style_text_color(g_theme_cur_lbl, lv_color_hex(cur->primary), 0);
    }
    for (int i = 0; i < UI_THEME_COUNT; i++) {
        if (!g_theme_btns[i]) continue;
        const ui_theme_preset_t *p = ui_theme_get_preset(i);
        bool sel = (i == cur_id);
        lv_obj_set_style_bg_color(g_theme_btns[i], lv_color_hex(sel ? p->soft_bg : UI_COLOR_WHITE), 0);
        lv_obj_set_style_border_color(g_theme_btns[i], lv_color_hex(sel ? p->primary : UI_COLOR_BORDER), 0);
        lv_obj_set_style_border_width(g_theme_btns[i], sel ? 2 : 1, 0);
    }
}

/**
 * @brief  主题变更监听回调，将当前主题主色同步应用至主工作台与弹窗各交互控件
 */
static void apply_main_theme(void)
{
    const ui_theme_preset_t *th = ui_theme_current();
    update_nav_styles(g_cur_tab);
    refresh_theme_pick_ui();
    refresh_ava_pick_ui();

    if (g_home_w_icon) {
        lv_obj_set_style_bg_color(g_home_w_icon, lv_color_hex(th->soft_bg), 0);
        lv_obj_set_style_border_color(g_home_w_icon, lv_color_hex(th->primary), 0);
    }
    if (g_set_led_sw) {
        lv_obj_set_style_bg_color(g_set_led_sw, lv_color_hex(th->primary), LV_PART_INDICATOR | LV_STATE_CHECKED);
    }
    if (g_prof_save_btn) {
        lv_obj_set_style_bg_color(g_prof_save_btn, lv_color_hex(th->primary), 0);
        lv_obj_set_style_bg_color(g_prof_save_btn, lv_color_hex(th->primary_press), LV_STATE_PRESSED);
    }
    if (g_upload_import_btn) {
        lv_obj_set_style_bg_color(g_upload_import_btn, lv_color_hex(th->primary), 0);
        lv_obj_set_style_bg_color(g_upload_import_btn, lv_color_hex(th->primary_press), LV_STATE_PRESSED);
    }
    ui_pinyin_kb_apply_theme(g_modal_kb);
}

/**
 * @brief  刷新所有头像展示位（弹窗网格、设置页资料卡、侧栏顶部头像）的位图与槽位名称
 */
static void refresh_all_avatar_previews(void)
{
    for (int i = 0; i < AVATAR_IMG_COUNT; i++) {
        if (g_ava_pick_box[i]) avatar_widget_set_id(g_ava_pick_box[i], (uint8_t)i);
        if (g_ava_pick_lbl[i]) lv_label_set_text(g_ava_pick_lbl[i], avatar_get_name((uint8_t)i));
    }
    if (g_set_ava_box) avatar_widget_set_id(g_set_ava_box, g_self_user.avatar_id);
    if (g_side_ava)    avatar_widget_set_id(g_side_ava, g_self_user.avatar_id);
}

static void rebuild_upload_file_list(const char *dir_path);

/**
 * @brief  将指定本地图片文件导入到当前选中的头像槽位并刷新界面预览
 * @param  path  待导入的本地图片文件路径（支持 JPG/PNG/BMP/RAW）
 */
static void do_import_avatar_path(const char *path)
{
    char err[96] = {0}; /* err: 图片解码或导入失败时的诊断信息缓冲区 */
    if (avatar_assets_import_file(g_pick_ava, path, err, sizeof(err)) == 0) {
        g_self_user.avatar_id = g_pick_ava;
        refresh_all_avatar_previews();
        refresh_ava_pick_ui();
        app_ui_set_self_user(&g_self_user);
        ui_anim_modal_hide(g_upload_modal, g_upload_dlg, 160);
        char tip[128]; /* tip: 导入成功后的 Toast 提示文本缓冲区 */
        snprintf(tip, sizeof(tip), "已上传本地图片到头像槽 #%u（点“保存并同步”生效）", g_pick_ava + 1);
        ui_show_toast(tip, false);
    } else {
        ui_show_toast(err[0] ? err : "图片导入失败", true);
    }
}

/**
 * @brief  上传弹窗文件列表行点击回调，导入对应索引的扫描图片
 * @param  e  LVGL 点击事件对象（user_data 携带 g_scan_items 数组下标）
 */
static void on_upload_file_clicked(lv_event_t *e)
{
    int idx = (int)(intptr_t)lv_event_get_user_data(e);
    if (idx >= 0 && idx < g_scan_cnt) {
        do_import_avatar_path(g_scan_items[idx].path);
    }
}

/**
 * @brief  上传弹窗“路径导入”按钮点击回调，按手动输入路径导入头像
 * @param  e  LVGL 点击事件对象
 */
static void on_upload_manual_import(lv_event_t *e)
{
    (void)e;
    if (!g_upload_path_ta) return;
    const char *p = lv_textarea_get_text(g_upload_path_ta);
    do_import_avatar_path(p);
}

/**
 * @brief  上传弹窗快捷目录按钮点击回调，按预设模式切换并重新扫描图片目录
 * @param  e  LVGL 点击事件对象（user_data：0=头像目录，1=当前工程目录，2=NFS共享或系统图片目录）
 */
static void on_upload_dir_switch(lv_event_t *e)
{
    int mode = (int)(intptr_t)lv_event_get_user_data(e);
    if (mode == 0) {
        rebuild_upload_file_list("assets/avatars");
    } else if (mode == 1) {
        rebuild_upload_file_list(".");
    } else {
#if defined(IM_TARGET_RK3568)
        rebuild_upload_file_list("/mnt/nfs");
#else
        const char *home = getenv("HOME");
        char pic[160]; /* pic: 桌面端宿主机的用户 Pictures 目录路径缓冲区 */
        if (home && home[0]) {
            snprintf(pic, sizeof(pic), "%.120s/Pictures", home);
            rebuild_upload_file_list(pic);
        } else {
            rebuild_upload_file_list("/tmp");
        }
#endif
    }
}

/**
 * @brief  上传弹窗“恢复默认卡通”按钮点击回调，将当前槽位还原为内置头像
 * @param  e  LVGL 点击事件对象
 */
static void on_upload_reset_builtin(lv_event_t *e)
{
    (void)e;
    avatar_assets_reset_builtin(g_pick_ava);
    refresh_all_avatar_previews();
    app_ui_set_self_user(&g_self_user);
    ui_anim_modal_hide(g_upload_modal, g_upload_dlg, 160);
    ui_show_toast("已恢复当前槽位为默认卡通头像", false);
}

/**
 * @brief  打开本地图片上传模态弹窗并自动扫描可用图片目录
 * @param  e  LVGL 点击事件对象
 */
static void on_open_upload_modal(lv_event_t *e)
{
    (void)e;
    if (!g_upload_modal) return;
    /* 优先扫描 assets/avatars，若无图片则自动回退扫描当前工作目录 */
    rebuild_upload_file_list("assets/avatars");
    if (g_scan_cnt == 0) {
        rebuild_upload_file_list(".");
    }
    ui_anim_modal_show(g_upload_modal, g_upload_dlg, 220);
}

static void on_modal_ta_event(lv_event_t *e)
{
    lv_event_code_t code = lv_event_get_code(e);
    if ((code == LV_EVENT_CLICKED || code == LV_EVENT_FOCUSED) && g_modal_kb) {
        ui_pinyin_kb_show(g_modal_kb, lv_event_get_target(e));
    }
}

static void on_modal_kb_event(lv_event_t *e)
{
    lv_event_code_t code = lv_event_get_code(e);
    if (code == LV_EVENT_READY || code == LV_EVENT_CANCEL) {
        ui_pinyin_kb_hide(g_modal_kb);
    }
}

/**
 * @brief  关闭本地图片上传模态弹窗
 * @param  e  LVGL 点击事件对象
 */
static void on_close_upload_modal(lv_event_t *e)
{
    (void)e;
    ui_pinyin_kb_hide(g_modal_kb);
    ui_anim_modal_hide(g_upload_modal, g_upload_dlg, 160);
}

/**
 * @brief  扫描指定目录并重建上传弹窗中的图片文件列表 UI
 * @param  dir_path  待扫描的本地目录路径
 */
static void rebuild_upload_file_list(const char *dir_path)
{
    if (!g_upload_list || !dir_path) return;
    snprintf(g_cur_scan_dir, sizeof(g_cur_scan_dir), "%s", dir_path);
    g_scan_cnt = avatar_assets_scan_dir(dir_path, g_scan_items, AVATAR_SCAN_MAX);

    if (g_upload_dir_lbl) {
        lv_label_set_text_fmt(g_upload_dir_lbl, "当前目录：%s  （共找到 %d 张图片 · 点击即导入到头像槽 #%u）",
                              dir_path, g_scan_cnt, g_pick_ava + 1);
    }

    lv_obj_clean(g_upload_list);
    if (g_scan_cnt == 0) {
        lv_obj_t *empty = lv_label_create(g_upload_list);
        lv_label_set_text(empty, "该目录暂无 JPG/PNG/BMP 图片，请将照片放入 assets/avatars/ 或切换目录");
        lv_obj_set_style_text_font(empty, font_zh_14(), 0);
        lv_obj_set_style_text_color(empty, lv_color_hex(UI_COLOR_MUTED), 0);
        return;
    }

    for (int i = 0; i < g_scan_cnt; i++) {
        lv_obj_t *row = lv_obj_create(g_upload_list); /* row: 单条可点击图片文件列表项容器 */
        lv_obj_set_size(row, LV_PCT(100), 46);
        lv_obj_set_style_bg_color(row, lv_color_hex(UI_COLOR_WHITE), 0);
        lv_obj_set_style_bg_color(row, lv_color_hex(ui_theme_current()->soft_bg), LV_STATE_PRESSED);
        lv_obj_set_style_border_color(row, lv_color_hex(UI_COLOR_BORDER), 0);
        lv_obj_set_style_border_width(row, 1, 0);
        lv_obj_set_style_radius(row, 10, 0);
        lv_obj_set_style_pad_hor(row, 14, 0);
        lv_obj_set_flex_flow(row, LV_FLEX_FLOW_ROW);
        lv_obj_set_flex_align(row, LV_FLEX_ALIGN_SPACE_BETWEEN, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
        lv_obj_set_scrollable(row, false);
        lv_obj_set_clickable(row, true);
        lv_obj_add_event_cb(row, on_upload_file_clicked, LV_EVENT_CLICKED, (void *)(intptr_t)i);

        lv_obj_t *nl = lv_label_create(row); /* nl: 图片文件名标签 */
        lv_label_set_text_fmt(nl, LV_SYMBOL_IMAGE "  %s", g_scan_items[i].name);
        lv_obj_set_style_text_font(nl, font_zh_14(), 0);
        lv_obj_set_style_text_color(nl, lv_color_hex(UI_COLOR_INK), 0);
        lv_obj_set_clickable(nl, false);

        lv_obj_t *sl = lv_label_create(row); /* sl: 图片文件大小（KB）标签 */
        lv_label_set_text_fmt(sl, "%u KB  " LV_SYMBOL_UPLOAD, g_scan_items[i].size_kb);
        lv_obj_set_style_text_font(sl, font_zh_14(), 0);
        lv_obj_set_style_text_color(sl, lv_color_hex(UI_COLOR_MUTED), 0);
        lv_obj_set_clickable(sl, false);
    }
}

/**
 * @brief  设置页主题配色按钮点击回调，切换全局主题并提示用户
 * @param  e  LVGL 点击事件对象（user_data 携带主题预设索引）
 */
static void on_theme_pick(lv_event_t *e)
{
    int id = (int)(intptr_t)lv_event_get_user_data(e);
    ui_theme_set_id(id);
    char tip[64]; /* tip: 主题切换提示文本缓冲区 */
    snprintf(tip, sizeof(tip), "主题色已切换为「%s」", ui_theme_current()->name);
    ui_show_toast(tip, false);
}

/**
 * @brief  个人资料弹窗头像网格项点击回调，更新待选头像槽位索引
 * @param  e  LVGL 点击事件对象（user_data 携带头像槽位索引）
 */
static void on_ava_pick(lv_event_t *e)
{
    g_pick_ava = (uint8_t)(intptr_t)lv_event_get_user_data(e);
    refresh_ava_pick_ui();
}

/**
 * @brief  打开个人资料编辑模态弹窗并回填当前用户签名与头像选中态
 * @param  e  LVGL 点击事件对象
 */
static void on_open_prof_modal(lv_event_t *e)
{
    (void)e;
    lv_textarea_set_text(g_ta_sig, g_self_user.signature);
    g_pick_ava = g_self_user.avatar_id % AVATAR_IMG_COUNT;
    refresh_ava_pick_ui();
    ui_anim_modal_show(g_prof_modal, g_prof_dlg, 220);
}

/**
 * @brief  关闭个人资料编辑模态弹窗（不保存未提交修改）
 * @param  e  LVGL 点击事件对象
 */
static void on_close_prof_modal(lv_event_t *e)
{
    (void)e;
    ui_pinyin_kb_hide(g_modal_kb);
    ui_anim_modal_hide(g_prof_modal, g_prof_dlg, 160);
}

/**
 * @brief  个人资料弹窗“保存并同步”按钮点击回调，提交新签名与头像至上层业务模块
 * @param  e  LVGL 点击事件对象
 */
static void on_save_prof_modal(lv_event_t *e)
{
    (void)e;
    ui_pinyin_kb_hide(g_modal_kb);
    const char *sig = lv_textarea_get_text(g_ta_sig); /* sig: 输入框中的新个性签名字符串 */
    snprintf(g_self_user.signature, sizeof(g_self_user.signature), "%s", sig ? sig : "");
    g_self_user.avatar_id = g_pick_ava;
    app_ui_set_self_user(&g_self_user);
    if (g_cbs.on_update_profile) {
        g_cbs.on_update_profile(g_self_user.signature, g_self_user.avatar_id);
    }
    ui_anim_modal_hide(g_prof_modal, g_prof_dlg, 160);
    ui_show_toast("个人资料已更新并同步全员！", false);
}

/**
 * @brief  设置页 LED/蜂鸣器提醒开关状态变更回调
 * @param  e  LVGL 值变更事件对象
 */
static void on_led_switch_changed(lv_event_t *e)
{
    lv_obj_t *sw = lv_event_get_target(e);
    bool en = lv_obj_has_state(sw, LV_STATE_CHECKED); /* en: 硬件消息提醒使能状态 */
    if (g_cbs.on_toggle_led) g_cbs.on_toggle_led(en);
    ui_show_toast(en ? "已开启 LED / 蜂鸣器新消息提醒" : "已关闭 LED / 蜂鸣器提醒", false);
}

/**
 * @brief  设置页“退出登录”按钮点击回调，通知业务层执行登出流程
 * @param  e  LVGL 点击事件对象
 */
static void on_logout_clicked(lv_event_t *e)
{
    (void)e;
    if (g_cbs.on_logout) g_cbs.on_logout();
}

/* ==================== 首页仪表盘视图构建 ==================== */

/**
 * @brief  构建首页仪表盘面板（时钟、实时天气、硬件状态、在线联系人与快捷入口）
 * @param  parent  右侧内容堆栈父容器
 */
static void build_home_pane(lv_obj_t *parent)
{
    g_pane_home = lv_obj_create(parent);
    lv_obj_set_size(g_pane_home, LV_PCT(100), LV_PCT(100));
    lv_obj_set_style_bg_color(g_pane_home, lv_color_hex(UI_COLOR_BG), 0);
    lv_obj_set_style_border_width(g_pane_home, 0, 0);
    lv_obj_set_style_pad_all(g_pane_home, 18, 0);
    lv_obj_set_style_pad_row(g_pane_home, 14, 0);
    lv_obj_set_flex_flow(g_pane_home, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_scrollable(g_pane_home, false);

    /* 第 1 行：大号电子时钟卡（左）+ 实时天气信息卡（右） */
    lv_obj_t *row1 = lv_obj_create(g_pane_home); /* row1: 首行横向 Flex 容器 */
    lv_obj_set_size(row1, LV_PCT(100), 156);
    lv_obj_set_style_bg_opa(row1, LV_OPA_TRANSP, 0);
    lv_obj_set_style_border_width(row1, 0, 0);
    lv_obj_set_style_pad_all(row1, 0, 0);
    lv_obj_set_flex_flow(row1, LV_FLEX_FLOW_ROW);
    lv_obj_set_style_pad_column(row1, 14, 0);
    lv_obj_set_scrollable(row1, false);

    lv_obj_t *clk_card = create_paper_card(row1, 16); /* clk_card: 首页电子时钟卡片 */
    lv_obj_set_flex_grow(clk_card, 1);
    lv_obj_set_height(clk_card, LV_PCT(100));
    lv_obj_set_style_pad_all(clk_card, 22, 0);
    lv_obj_set_flex_flow(clk_card, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_flex_align(clk_card, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_START);
    lv_obj_set_style_pad_row(clk_card, 6, 0);

    g_home_clock = lv_label_create(clk_card);
    lv_label_set_text(g_home_clock, "14:26");
    lv_obj_set_style_text_font(g_home_clock, font_zh_48(), 0);
    lv_obj_set_style_text_color(g_home_clock, lv_color_hex(UI_COLOR_INK), 0);

    g_home_date = lv_label_create(clk_card);
    lv_label_set_text(g_home_date, "11月26日 周四");
    lv_obj_set_style_text_font(g_home_date, font_zh_16(), 0);
    lv_obj_set_style_text_color(g_home_date, lv_color_hex(UI_COLOR_MUTED), 0);

    lv_obj_t *w_card = create_paper_card(row1, 16); /* w_card: 可点击刷新的实时天气卡片 */
    lv_obj_set_flex_grow(w_card, 1);
    lv_obj_set_height(w_card, LV_PCT(100));
    lv_obj_set_style_pad_all(w_card, 20, 0);
    lv_obj_set_flex_flow(w_card, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(w_card, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    lv_obj_set_style_pad_column(w_card, 20, 0);
    lv_obj_set_clickable(w_card, true);
    lv_obj_add_event_cb(w_card, on_home_weather_clicked, LV_EVENT_CLICKED, NULL);

    lv_obj_t *w_icon = lv_obj_create(w_card);
    lv_obj_set_size(w_icon, 74, 74);
    lv_obj_set_style_radius(w_icon, 16, 0);
    lv_obj_set_style_bg_color(w_icon, lv_color_hex(ui_theme_current()->soft_bg), 0);
    lv_obj_set_style_border_color(w_icon, ui_theme_primary_color(), 0);
    lv_obj_set_style_border_width(w_icon, 2, 0);
    lv_obj_set_scrollable(w_icon, false);
    lv_obj_set_clickable(w_icon, false);
    g_home_w_icon = w_icon;
    lv_obj_t *wi_l = lv_label_create(w_icon);
    g_home_w_badge = wi_l;
    lv_obj_set_width(wi_l, LV_PCT(100));
    lv_label_set_long_mode(wi_l, LV_LABEL_LONG_MODE_DOTS);
    lv_label_set_text(wi_l, "天气");
    lv_obj_set_style_text_font(wi_l, font_zh_14(), 0);
    lv_obj_set_style_text_align(wi_l, LV_TEXT_ALIGN_CENTER, 0);
    lv_obj_set_style_text_color(wi_l, lv_color_hex(UI_COLOR_INK), 0);
    lv_obj_center(wi_l);

    lv_obj_t *w_col = lv_obj_create(w_card);
    lv_obj_set_flex_grow(w_col, 1);
    lv_obj_set_height(w_col, LV_SIZE_CONTENT);
    lv_obj_set_style_bg_opa(w_col, LV_OPA_TRANSP, 0);
    lv_obj_set_style_border_width(w_col, 0, 0);
    lv_obj_set_style_pad_all(w_col, 0, 0);
    lv_obj_set_style_pad_row(w_col, 4, 0);
    lv_obj_set_flex_flow(w_col, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_clickable(w_col, false);

    g_home_w_temp = lv_label_create(w_col);
    lv_label_set_text(g_home_w_temp, "--°C");
    lv_obj_set_style_text_font(g_home_w_temp, font_zh_28(), 0);
    lv_obj_set_style_text_color(g_home_w_temp, lv_color_hex(UI_COLOR_INK), 0);

    g_home_w_desc = lv_label_create(w_col);
    lv_obj_set_width(g_home_w_desc, LV_PCT(100));
    lv_label_set_long_mode(g_home_w_desc, LV_LABEL_LONG_MODE_DOTS);
    lv_obj_set_style_text_font(g_home_w_desc, font_zh_16(), 0);
    lv_obj_set_style_text_color(g_home_w_desc, lv_color_hex(UI_COLOR_INK_SOFT), 0);

    g_home_w_meta = lv_label_create(w_col);
    lv_label_set_text(g_home_w_meta, "湿度 --%  |  风速 -- km/h");
    lv_obj_set_style_text_font(g_home_w_meta, font_zh_14(), 0);
    lv_obj_set_style_text_color(g_home_w_meta, lv_color_hex(UI_COLOR_MUTED), 0);

    lv_obj_t *weather_picker = create_weather_button(w_card, "切换城市", on_weather_picker_open, NULL);
    lv_obj_set_ignore_layout(weather_picker, true);
    lv_obj_set_size(weather_picker, 88, 40);
    lv_obj_align(weather_picker, LV_ALIGN_TOP_RIGHT, 10, -10);

    /* 第 2 行：RK3568 SoC 温度监控卡（左）+ 网络状态与本机 IP 卡（右） */
    lv_obj_t *row2 = lv_obj_create(g_pane_home); /* row2: 次行横向 Flex 容器 */
    lv_obj_set_size(row2, LV_PCT(100), 96);
    lv_obj_set_style_bg_opa(row2, LV_OPA_TRANSP, 0);
    lv_obj_set_style_border_width(row2, 0, 0);
    lv_obj_set_style_pad_all(row2, 0, 0);
    lv_obj_set_flex_flow(row2, LV_FLEX_FLOW_ROW);
    lv_obj_set_style_pad_column(row2, 14, 0);
    lv_obj_set_scrollable(row2, false);

    lv_obj_t *cpu_card = create_paper_card(row2, 14); /* cpu_card: CPU 温度状态卡片 */
    lv_obj_set_flex_grow(cpu_card, 1);
    lv_obj_set_height(cpu_card, LV_PCT(100));
    lv_obj_set_style_pad_hor(cpu_card, 22, 0);
    lv_obj_set_flex_flow(cpu_card, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(cpu_card, LV_FLEX_ALIGN_SPACE_BETWEEN, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);

    lv_obj_t *cl_col = lv_obj_create(cpu_card);
    lv_obj_set_size(cl_col, LV_SIZE_CONTENT, LV_SIZE_CONTENT);
    lv_obj_set_style_bg_opa(cl_col, LV_OPA_TRANSP, 0);
    lv_obj_set_style_border_width(cl_col, 0, 0);
    lv_obj_set_style_pad_all(cl_col, 0, 0);
    lv_obj_set_flex_flow(cl_col, LV_FLEX_FLOW_COLUMN);
    lv_obj_t *c1 = lv_label_create(cl_col);
    lv_label_set_text(c1, "RK3568");
    lv_obj_set_style_text_font(c1, font_zh_16(), 0);
    lv_obj_set_style_text_color(c1, lv_color_hex(UI_COLOR_INK), 0);
    lv_obj_t *c2 = lv_label_create(cl_col);
    lv_label_set_text(c2, "CPU 温度 (sysfs)");
    lv_obj_set_style_text_font(c2, font_zh_14(), 0);
    lv_obj_set_style_text_color(c2, lv_color_hex(UI_COLOR_MUTED), 0);

    g_home_cpu_lbl = lv_label_create(cpu_card);
    lv_label_set_text(g_home_cpu_lbl, "45°C");
    lv_obj_set_style_text_font(g_home_cpu_lbl, font_zh_28(), 0);
    lv_obj_set_style_text_color(g_home_cpu_lbl, lv_color_hex(UI_COLOR_INK), 0);

    lv_obj_t *net_card = create_paper_card(row2, 14); /* net_card: 网络连通性与本机 IP 卡片 */
    lv_obj_set_flex_grow(net_card, 1);
    lv_obj_set_height(net_card, LV_PCT(100));
    lv_obj_set_style_pad_hor(net_card, 22, 0);
    lv_obj_set_flex_flow(net_card, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(net_card, LV_FLEX_ALIGN_SPACE_BETWEEN, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);

    lv_obj_t *nl_col = lv_obj_create(net_card);
    lv_obj_set_size(nl_col, LV_SIZE_CONTENT, LV_SIZE_CONTENT);
    lv_obj_set_style_bg_opa(nl_col, LV_OPA_TRANSP, 0);
    lv_obj_set_style_border_width(nl_col, 0, 0);
    lv_obj_set_style_pad_all(nl_col, 0, 0);
    lv_obj_set_flex_flow(nl_col, LV_FLEX_FLOW_COLUMN);
    lv_obj_t *n1 = lv_label_create(nl_col);
    lv_label_set_text(n1, LV_SYMBOL_WIFI "  网络");
    lv_obj_set_style_text_font(n1, font_zh_16(), 0);
    lv_obj_set_style_text_color(n1, lv_color_hex(UI_COLOR_INK), 0);
    g_home_net_st = lv_label_create(nl_col);
    lv_label_set_text(g_home_net_st, "连接中...");
    lv_obj_set_style_text_font(g_home_net_st, font_zh_14(), 0);
    lv_obj_set_style_text_color(g_home_net_st, lv_color_hex(UI_COLOR_MUTED), 0);

    g_home_net_ip = lv_label_create(net_card);
    lv_label_set_text(g_home_net_ip, g_local_ip);
    lv_obj_set_style_text_font(g_home_net_ip, font_zh_16(), 0);
    lv_obj_set_style_text_color(g_home_net_ip, lv_color_hex(UI_COLOR_INK), 0);

    /* 第 3 行：在线联系人头像概览卡（左）+ 公共聊天室/AI 助手快捷入口卡（右） */
    lv_obj_t *row3 = lv_obj_create(g_pane_home); /* row3: 第三行自适应高度 Flex 容器 */
    lv_obj_set_width(row3, LV_PCT(100));
    lv_obj_set_flex_grow(row3, 1);
    lv_obj_set_style_bg_opa(row3, LV_OPA_TRANSP, 0);
    lv_obj_set_style_border_width(row3, 0, 0);
    lv_obj_set_style_pad_all(row3, 0, 0);
    lv_obj_set_flex_flow(row3, LV_FLEX_FLOW_ROW);
    lv_obj_set_style_pad_column(row3, 14, 0);
    lv_obj_set_scrollable(row3, false);

    lv_obj_t *onl_card = create_paper_card(row3, 14); /* onl_card: 在线联系人摘要卡片 */
    lv_obj_set_flex_grow(onl_card, 1);
    lv_obj_set_height(onl_card, LV_PCT(100));
    lv_obj_set_style_pad_all(onl_card, 18, 0);
    lv_obj_set_style_pad_row(onl_card, 14, 0);
    lv_obj_set_flex_flow(onl_card, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_clickable(onl_card, true);
    lv_obj_add_event_cb(onl_card, on_home_contacts_clicked, LV_EVENT_CLICKED, NULL);

    g_home_online_t = lv_label_create(onl_card);
    lv_label_set_text(g_home_online_t, "在线联系人 (0)");
    lv_obj_set_style_text_font(g_home_online_t, font_zh_16(), 0);
    lv_obj_set_style_text_color(g_home_online_t, lv_color_hex(UI_COLOR_INK), 0);

    g_home_ava_row = lv_obj_create(onl_card);
    lv_obj_set_size(g_home_ava_row, LV_PCT(100), 56);
    lv_obj_set_style_bg_opa(g_home_ava_row, LV_OPA_TRANSP, 0);
    lv_obj_set_style_border_width(g_home_ava_row, 0, 0);
    lv_obj_set_style_pad_all(g_home_ava_row, 0, 0);
    lv_obj_set_flex_flow(g_home_ava_row, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(g_home_ava_row, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    lv_obj_set_style_pad_column(g_home_ava_row, 12, 0);
    lv_obj_set_scrollable(g_home_ava_row, false);
    lv_obj_set_clickable(g_home_ava_row, false);

    lv_obj_t *qk_card = create_paper_card(row3, 14); /* qk_card: 聊天室与 AI 会话快捷跳转卡片 */
    lv_obj_set_flex_grow(qk_card, 1);
    lv_obj_set_height(qk_card, LV_PCT(100));
    lv_obj_set_style_pad_hor(qk_card, 18, 0);
    lv_obj_set_style_pad_ver(qk_card, 10, 0);
    lv_obj_set_flex_flow(qk_card, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_flex_align(qk_card, LV_FLEX_ALIGN_SPACE_EVENLY, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER);

    lv_obj_t *q1 = lv_obj_create(qk_card); /* q1: 公共聊天室快捷条目 */
    lv_obj_set_size(q1, LV_PCT(100), 48);
    lv_obj_set_style_bg_color(q1, lv_color_hex(UI_COLOR_WHITE), 0);
    lv_obj_set_style_bg_color(q1, lv_color_hex(UI_COLOR_SURFACE), LV_STATE_PRESSED);
    lv_obj_set_style_border_color(q1, lv_color_hex(UI_COLOR_BORDER), 0);
    lv_obj_set_style_border_width(q1, 1, 0);
    lv_obj_set_style_border_side(q1, LV_BORDER_SIDE_BOTTOM, 0);
    lv_obj_set_style_radius(q1, 0, 0);
    lv_obj_set_style_pad_all(q1, 4, 0);
    lv_obj_set_flex_flow(q1, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(q1, LV_FLEX_ALIGN_SPACE_BETWEEN, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    lv_obj_set_scrollable(q1, false);
    lv_obj_set_clickable(q1, true);
    lv_obj_add_event_cb(q1, on_home_chatroom_clicked, LV_EVENT_CLICKED, NULL);
    lv_obj_t *q1l = lv_label_create(q1);
    lv_label_set_text(q1l, "公共聊天室（TCP 群聊）");
    lv_obj_set_style_text_font(q1l, font_zh_16(), 0);
    lv_obj_set_style_text_color(q1l, lv_color_hex(UI_COLOR_INK), 0);
    lv_obj_t *q1r = lv_label_create(q1);
    lv_label_set_text(q1r, ">");
    lv_obj_set_style_text_color(q1r, lv_color_hex(UI_COLOR_MUTED), 0);

    lv_obj_t *q2 = lv_obj_create(qk_card); /* q2: AI 智能助手快捷条目 */
    lv_obj_set_size(q2, LV_PCT(100), 48);
    lv_obj_set_style_bg_color(q2, lv_color_hex(UI_COLOR_WHITE), 0);
    lv_obj_set_style_bg_color(q2, lv_color_hex(UI_COLOR_SURFACE), LV_STATE_PRESSED);
    lv_obj_set_style_border_width(q2, 0, 0);
    lv_obj_set_style_pad_all(q2, 4, 0);
    lv_obj_set_flex_flow(q2, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(q2, LV_FLEX_ALIGN_SPACE_BETWEEN, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    lv_obj_set_scrollable(q2, false);
    lv_obj_set_clickable(q2, true);
    lv_obj_add_event_cb(q2, on_home_ai_clicked, LV_EVENT_CLICKED, NULL);
    lv_obj_t *q2l = lv_label_create(q2);
    lv_label_set_text(q2l, "AI 智能助手（DeepSeek）");
    lv_obj_set_style_text_font(q2l, font_zh_16(), 0);
    lv_obj_set_style_text_color(q2l, lv_color_hex(UI_COLOR_INK), 0);
    lv_obj_t *q2r = lv_label_create(q2);
    lv_label_set_text(q2r, ">");
    lv_obj_set_style_text_color(q2r, lv_color_hex(UI_COLOR_MUTED), 0);

    /* 第 4 行：底部媒体与娱乐快捷入口条 */
    lv_obj_t *mbar = create_paper_card(g_pane_home, 14); /* mbar: 底部音视频快捷导航卡片 */
    lv_obj_set_size(mbar, LV_PCT(100), 58);
    lv_obj_set_style_pad_hor(mbar, 22, 0);
    lv_obj_set_flex_flow(mbar, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(mbar, LV_FLEX_ALIGN_SPACE_BETWEEN, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);

    lv_obj_t *ml = lv_label_create(mbar);
    lv_label_set_text(ml, "媒体与娱乐快捷入口");
    lv_obj_set_style_text_font(ml, font_zh_16(), 0);
    lv_obj_set_style_text_color(ml, lv_color_hex(UI_COLOR_INK), 0);

    lv_obj_t *mbtns = lv_obj_create(mbar);
    lv_obj_set_size(mbtns, LV_SIZE_CONTENT, LV_SIZE_CONTENT);
    lv_obj_set_style_bg_opa(mbtns, LV_OPA_TRANSP, 0);
    lv_obj_set_style_border_width(mbtns, 0, 0);
    lv_obj_set_style_pad_all(mbtns, 0, 0);
    lv_obj_set_flex_flow(mbtns, LV_FLEX_FLOW_ROW);
    lv_obj_set_style_pad_column(mbtns, 14, 0);

    lv_obj_t *bm = lv_button_create(mbtns);
    lv_obj_set_size(bm, 110, 36);
    lv_obj_set_style_bg_color(bm, lv_color_hex(UI_COLOR_SURFACE), 0);
    lv_obj_set_style_border_color(bm, lv_color_hex(UI_COLOR_BORDER), 0);
    lv_obj_set_style_border_width(bm, 1, 0);
    lv_obj_set_style_radius(bm, 8, 0);
    lv_obj_set_style_shadow_width(bm, 0, 0);
    lv_obj_add_event_cb(bm, on_home_music_clicked, LV_EVENT_CLICKED, NULL);
    lv_obj_t *bml = lv_label_create(bm);
    lv_label_set_text(bml, LV_SYMBOL_AUDIO " 音乐");
    lv_obj_set_style_text_font(bml, font_zh_14(), 0);
    lv_obj_set_style_text_color(bml, lv_color_hex(UI_COLOR_INK), 0);
    lv_obj_center(bml);

    lv_obj_t *bv = lv_button_create(mbtns);
    lv_obj_set_size(bv, 110, 36);
    lv_obj_set_style_bg_color(bv, lv_color_hex(UI_COLOR_SURFACE), 0);
    lv_obj_set_style_border_color(bv, lv_color_hex(UI_COLOR_BORDER), 0);
    lv_obj_set_style_border_width(bv, 1, 0);
    lv_obj_set_style_radius(bv, 8, 0);
    lv_obj_set_style_shadow_width(bv, 0, 0);
    lv_obj_add_event_cb(bv, on_home_video_clicked, LV_EVENT_CLICKED, NULL);
    lv_obj_t *bvl = lv_label_create(bv);
    lv_label_set_text(bvl, LV_SYMBOL_VIDEO " 视频");
    lv_obj_set_style_text_font(bvl, font_zh_14(), 0);
    lv_obj_set_style_text_color(bvl, lv_color_hex(UI_COLOR_INK), 0);
    lv_obj_center(bvl);
}

/* ==================== 设置页与模态弹窗构建 ==================== */

/**
 * @brief  向设置卡片容器追加一行标准键值配置项
 * @param  card     目标设置卡片容器
 * @param  title    左侧配置项标题文本
 * @param  val      右侧状态值文本（为 NULL 时不创建右侧标签，供调用方放置开关等自定义控件）
 * @param  divider  是否在行底部绘制 1px 分割线
 * @param  out_val  可选输出参数，用于回传右侧值标签对象指针
 * @return 新创建的配置行容器对象指针
 */
static lv_obj_t *add_setting_row(lv_obj_t *card, const char *title, const char *val,
                                 bool divider, lv_obj_t **out_val)
{
    lv_obj_t *r = lv_obj_create(card);
    lv_obj_set_size(r, LV_PCT(100), 54);
    lv_obj_set_style_bg_opa(r, LV_OPA_TRANSP, 0);
    lv_obj_set_style_border_color(r, lv_color_hex(UI_COLOR_BORDER), 0);
    lv_obj_set_style_border_width(r, divider ? 1 : 0, 0);
    lv_obj_set_style_border_side(r, LV_BORDER_SIDE_BOTTOM, 0);
    lv_obj_set_style_radius(r, 0, 0);
    lv_obj_set_style_pad_hor(r, 18, 0);
    lv_obj_set_flex_flow(r, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(r, LV_FLEX_ALIGN_SPACE_BETWEEN, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    lv_obj_set_scrollable(r, false);

    lv_obj_t *tl = lv_label_create(r);
    lv_label_set_text(tl, title);
    lv_obj_set_style_text_font(tl, font_zh_16(), 0);
    lv_obj_set_style_text_color(tl, lv_color_hex(UI_COLOR_INK), 0);

    if (val) {
        lv_obj_t *vl = lv_label_create(r);
        lv_label_set_text(vl, val);
        lv_obj_set_style_text_font(vl, font_zh_14(), 0);
        lv_obj_set_style_text_color(vl, lv_color_hex(UI_COLOR_MUTED), 0);
        if (out_val) *out_val = vl;
    }
    return r;
}

/**
 * @brief  构建设置页主界面及挂载在顶层的个人资料编辑、本地图片上传模态弹窗
 * @param  parent  右侧内容堆栈父容器
 */
static void build_settings_pane(lv_obj_t *parent)
{
    g_pane_settings = lv_obj_create(parent);
    lv_obj_set_size(g_pane_settings, LV_PCT(100), LV_PCT(100));
    lv_obj_set_style_bg_color(g_pane_settings, lv_color_hex(UI_COLOR_BG), 0);
    lv_obj_set_style_border_width(g_pane_settings, 0, 0);
    lv_obj_set_style_pad_all(g_pane_settings, 22, 0);
    lv_obj_set_style_pad_row(g_pane_settings, 14, 0);
    lv_obj_set_flex_flow(g_pane_settings, LV_FLEX_FLOW_COLUMN);

    lv_obj_t *hdr = lv_obj_create(g_pane_settings); /* hdr: 设置页顶部标题与退出登录操作栏 */
    lv_obj_set_size(hdr, LV_PCT(100), 40);
    lv_obj_set_style_bg_opa(hdr, LV_OPA_TRANSP, 0);
    lv_obj_set_style_border_width(hdr, 0, 0);
    lv_obj_set_style_pad_all(hdr, 0, 0);
    lv_obj_set_flex_flow(hdr, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(hdr, LV_FLEX_ALIGN_SPACE_BETWEEN, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);

    lv_obj_t *title = lv_label_create(hdr);
    lv_label_set_text(title, "设置");
    lv_obj_set_style_text_font(title, font_zh_28(), 0);
    lv_obj_set_style_text_color(title, lv_color_hex(UI_COLOR_INK), 0);

    lv_obj_t *btn_out = lv_button_create(hdr);
    lv_obj_set_size(btn_out, 108, 36);
    lv_obj_set_style_bg_color(btn_out, lv_color_hex(UI_COLOR_WHITE), 0);
    lv_obj_set_style_border_color(btn_out, lv_color_hex(UI_COLOR_RED), 0);
    lv_obj_set_style_border_width(btn_out, 1, 0);
    lv_obj_set_style_radius(btn_out, 8, 0);
    lv_obj_set_style_shadow_width(btn_out, 0, 0);
    lv_obj_add_event_cb(btn_out, on_logout_clicked, LV_EVENT_CLICKED, NULL);
    lv_obj_t *lo = lv_label_create(btn_out);
    lv_label_set_text(lo, "退出登录");
    lv_obj_set_style_text_font(lo, font_zh_14(), 0);
    lv_obj_set_style_text_color(lo, lv_color_hex(UI_COLOR_RED), 0);
    lv_obj_center(lo);

    /* 1. 个人资料入口卡片（点击打开头像与签名编辑弹窗） */
    lv_obj_t *pcard = create_paper_card(g_pane_settings, 14); /* pcard: 个人资料摘要卡片 */
    lv_obj_set_size(pcard, LV_PCT(100), 82);
    lv_obj_set_style_pad_hor(pcard, 18, 0);
    lv_obj_set_flex_flow(pcard, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(pcard, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    lv_obj_set_style_pad_column(pcard, 16, 0);
    lv_obj_set_clickable(pcard, true);
    lv_obj_add_event_cb(pcard, on_open_prof_modal, LV_EVENT_CLICKED, NULL);

    g_set_ava_box = avatar_widget_create(pcard, g_self_user.avatar_id, 54);

    lv_obj_t *pcol = lv_obj_create(pcard);
    lv_obj_set_flex_grow(pcol, 1);
    lv_obj_set_height(pcol, LV_SIZE_CONTENT);
    lv_obj_set_style_bg_opa(pcol, LV_OPA_TRANSP, 0);
    lv_obj_set_style_border_width(pcol, 0, 0);
    lv_obj_set_style_pad_all(pcol, 0, 0);
    lv_obj_set_flex_flow(pcol, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_clickable(pcol, false);

    lv_obj_t *pt = lv_label_create(pcol);
    lv_label_set_text(pt, "个人资料");
    lv_obj_set_style_text_font(pt, font_zh_16(), 0);
    lv_obj_set_style_text_color(pt, lv_color_hex(UI_COLOR_INK), 0);

    g_set_prof_sub = lv_label_create(pcol);
    lv_label_set_text(g_set_prof_sub, "--");
    lv_obj_set_style_text_font(g_set_prof_sub, font_zh_14(), 0);
    lv_obj_set_style_text_color(g_set_prof_sub, lv_color_hex(UI_COLOR_MUTED), 0);

    lv_obj_t *parr = lv_label_create(pcard);
    lv_label_set_text(parr, LV_SYMBOL_RIGHT);
    lv_obj_set_style_text_font(parr, font_zh_14(), 0);
    lv_obj_set_style_text_color(parr, lv_color_hex(UI_COLOR_MUTED), 0);

    /* 2. 主题配色选择卡片（支持动态换肤并持久化至本地配置） */
    lv_obj_t *tcard = create_paper_card(g_pane_settings, 14); /* tcard: 主题配色切换卡片 */
    lv_obj_set_size(tcard, LV_PCT(100), LV_SIZE_CONTENT);
    lv_obj_set_style_pad_all(tcard, 16, 0);
    lv_obj_set_style_pad_row(tcard, 12, 0);
    lv_obj_set_flex_flow(tcard, LV_FLEX_FLOW_COLUMN);

    lv_obj_t *thdr = lv_obj_create(tcard);
    lv_obj_set_size(thdr, LV_PCT(100), LV_SIZE_CONTENT);
    lv_obj_set_style_bg_opa(thdr, LV_OPA_TRANSP, 0);
    lv_obj_set_style_border_width(thdr, 0, 0);
    lv_obj_set_style_pad_all(thdr, 0, 0);
    lv_obj_set_flex_flow(thdr, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(thdr, LV_FLEX_ALIGN_SPACE_BETWEEN, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);

    lv_obj_t *tt = lv_label_create(thdr);
    lv_label_set_text(tt, "主题配色");
    lv_obj_set_style_text_font(tt, font_zh_16(), 0);
    lv_obj_set_style_text_color(tt, lv_color_hex(UI_COLOR_INK), 0);

    g_theme_cur_lbl = lv_label_create(thdr);
    lv_obj_set_style_text_font(g_theme_cur_lbl, font_zh_14(), 0);

    lv_obj_t *trow = lv_obj_create(tcard);
    lv_obj_set_size(trow, LV_PCT(100), LV_SIZE_CONTENT);
    lv_obj_set_style_bg_opa(trow, LV_OPA_TRANSP, 0);
    lv_obj_set_style_border_width(trow, 0, 0);
    lv_obj_set_style_pad_all(trow, 2, 0);
    lv_obj_set_flex_flow(trow, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(trow, LV_FLEX_ALIGN_SPACE_BETWEEN, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    lv_obj_set_style_pad_column(trow, 10, 0);
    lv_obj_set_scrollable(trow, false);

    for (int i = 0; i < UI_THEME_COUNT; i++) {
        const ui_theme_preset_t *p = ui_theme_get_preset(i);
        lv_obj_t *tb = lv_obj_create(trow);
        lv_obj_set_flex_grow(tb, 1);
        lv_obj_set_height(tb, 44);
        lv_obj_set_style_radius(tb, 10, 0);
        lv_obj_set_style_pad_hor(tb, 8, 0);
        lv_obj_set_flex_flow(tb, LV_FLEX_FLOW_ROW);
        lv_obj_set_flex_align(tb, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
        lv_obj_set_style_pad_column(tb, 7, 0);
        lv_obj_set_scrollable(tb, false);
        lv_obj_set_clickable(tb, true);
        lv_obj_add_event_cb(tb, on_theme_pick, LV_EVENT_CLICKED, (void *)(intptr_t)i);

        lv_obj_t *dot = lv_obj_create(tb);
        lv_obj_set_size(dot, 16, 16);
        lv_obj_set_style_radius(dot, LV_RADIUS_CIRCLE, 0);
        lv_obj_set_style_bg_color(dot, lv_color_hex(p->primary), 0);
        lv_obj_set_style_border_width(dot, 0, 0);
        lv_obj_set_clickable(dot, false);

        lv_obj_t *tl = lv_label_create(tb);
        lv_label_set_text(tl, p->name);
        lv_obj_set_style_text_font(tl, font_zh_14(), 0);
        lv_obj_set_style_text_color(tl, lv_color_hex(UI_COLOR_INK), 0);
        lv_obj_set_clickable(tl, false);

        g_theme_btns[i] = tb;
    }

    /* 3. 后端与第三方服务状态卡片 */
    lv_obj_t *scard = create_paper_card(g_pane_settings, 14); /* scard: 服务器、AI 与天气服务状态卡片 */
    lv_obj_set_size(scard, LV_PCT(100), LV_SIZE_CONTENT);
    lv_obj_set_style_pad_all(scard, 0, 0);
    lv_obj_set_flex_flow(scard, LV_FLEX_FLOW_COLUMN);

    char srv_buf[96]; /* srv_buf: 服务器 IP/TCP/UDP 端口格式化文本缓冲区 */
    snprintf(srv_buf, sizeof(srv_buf), "%s:%u / UDP %u", g_cfg.server_ip, g_cfg.server_port, g_udp_port);
    add_setting_row(scard, "服务器配置", srv_buf, true, &g_set_srv_val);
    add_setting_row(scard, "AI 服务 (DeepSeek)", "已就绪", true, &g_set_ai_val);
    lv_obj_t *weather_row = add_setting_row(scard, "天气城市", NULL, false, NULL);
    lv_obj_t *weather_actions = lv_obj_create(weather_row);
    lv_obj_remove_style_all(weather_actions);
    lv_obj_set_size(weather_actions, LV_SIZE_CONTENT, LV_SIZE_CONTENT);
    lv_obj_set_flex_flow(weather_actions, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(weather_actions, LV_FLEX_ALIGN_END, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    lv_obj_set_style_pad_column(weather_actions, 12, 0);
    lv_obj_set_scrollable(weather_actions, false);

    g_set_w_val = lv_label_create(weather_actions);
    lv_obj_set_style_text_font(g_set_w_val, font_zh_14(), 0);
    lv_obj_set_style_text_color(g_set_w_val, lv_color_hex(UI_COLOR_MUTED), 0);
    lv_obj_t *weather_picker = create_weather_button(weather_actions, "切换城市", on_weather_picker_open, NULL);
    lv_obj_set_size(weather_picker, 92, 40);

    /* 4. 硬件外设提醒与系统信息卡片 */
    lv_obj_t *hcard = create_paper_card(g_pane_settings, 14); /* hcard: 硬件告警开关与设备信息卡片 */
    lv_obj_set_size(hcard, LV_PCT(100), LV_SIZE_CONTENT);
    lv_obj_set_style_pad_all(hcard, 0, 0);
    lv_obj_set_flex_flow(hcard, LV_FLEX_FLOW_COLUMN);

    lv_obj_t *led_row = add_setting_row(hcard, "LED / 蜂鸣器新消息提醒 (GPIO120/111)", NULL, true, NULL);
    lv_obj_t *sw = lv_switch_create(led_row);
    lv_obj_add_state(sw, LV_STATE_CHECKED);
    lv_obj_set_style_bg_color(sw, ui_theme_primary_color(), LV_PART_INDICATOR | LV_STATE_CHECKED);
    lv_obj_add_event_cb(sw, on_led_switch_changed, LV_EVENT_VALUE_CHANGED, NULL);
    g_set_led_sw = sw;

    add_setting_row(hcard, "关于本机", "RK3568 · LVGL 9.6 · 主题换肤 + 图片头像", false, NULL);

    /* 个人资料编辑模态弹窗（挂载于 lv_layer_top 以覆盖全部底层页面） */
    g_prof_modal = lv_obj_create(lv_layer_top());
    lv_obj_set_size(g_prof_modal, LV_PCT(100), LV_PCT(100));
    lv_obj_set_style_bg_color(g_prof_modal, lv_color_hex(0x0F172A), 0);
    lv_obj_set_style_bg_opa(g_prof_modal, LV_OPA_50, 0);
    lv_obj_set_style_border_width(g_prof_modal, 0, 0);
    lv_obj_set_scrollable(g_prof_modal, false);
    lv_obj_set_hidden(g_prof_modal, true);

    lv_obj_t *dlg = create_paper_card(g_prof_modal, 18); /* dlg: 个人资料编辑居中对话框容器 */
    g_prof_dlg = dlg;
    lv_obj_set_size(dlg, 560, 420);
    lv_obj_center(dlg);
    lv_obj_set_style_pad_all(dlg, 22, 0);
    lv_obj_set_style_pad_row(dlg, 12, 0);
    lv_obj_set_flex_flow(dlg, LV_FLEX_FLOW_COLUMN);

    lv_obj_t *dt = lv_label_create(dlg);
    lv_label_set_text(dt, "编辑个人资料");
    lv_obj_set_style_text_font(dt, font_zh_20(), 0);
    lv_obj_set_style_text_color(dt, lv_color_hex(UI_COLOR_INK), 0);

    g_ta_sig = lv_textarea_create(dlg);
    lv_obj_set_size(g_ta_sig, LV_PCT(100), 44);
    lv_textarea_set_one_line(g_ta_sig, true);
    lv_textarea_set_placeholder_text(g_ta_sig, "输入你的个性签名...");
    lv_obj_set_style_text_font(g_ta_sig, font_zh_16(), 0);
    lv_obj_set_style_bg_color(g_ta_sig, lv_color_hex(UI_COLOR_SURFACE), 0);
    lv_obj_set_style_border_color(g_ta_sig, lv_color_hex(UI_COLOR_BORDER_DARK), 0);
    lv_obj_set_style_border_width(g_ta_sig, 1, 0);
    lv_obj_set_style_text_color(g_ta_sig, lv_color_hex(UI_COLOR_INK), 0);
    lv_obj_add_event_cb(g_ta_sig, on_modal_ta_event, LV_EVENT_ALL, NULL);

    lv_obj_t *agrid = lv_obj_create(dlg); /* agrid: 8 槽位 4x2 位图头像选择网格容器 */
    lv_obj_set_size(agrid, LV_PCT(100), 210);
    lv_obj_set_style_bg_opa(agrid, LV_OPA_TRANSP, 0);
    lv_obj_set_style_border_width(agrid, 0, 0);
    lv_obj_set_style_pad_all(agrid, 2, 0);
    lv_obj_set_flex_flow(agrid, LV_FLEX_FLOW_ROW_WRAP);
    lv_obj_set_flex_align(agrid, LV_FLEX_ALIGN_SPACE_BETWEEN, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_SPACE_EVENLY);
    lv_obj_set_style_pad_row(agrid, 10, 0);
    lv_obj_set_style_pad_column(agrid, 10, 0);
    lv_obj_set_scrollable(agrid, false);

    for (int i = 0; i < AVATAR_IMG_COUNT; i++) {
        lv_obj_t *item = lv_obj_create(agrid);
        lv_obj_set_size(item, 118, 94);
        lv_obj_set_style_radius(item, 12, 0);
        lv_obj_set_style_pad_ver(item, 8, 0);
        lv_obj_set_style_pad_hor(item, 4, 0);
        lv_obj_set_flex_flow(item, LV_FLEX_FLOW_COLUMN);
        lv_obj_set_flex_align(item, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
        lv_obj_set_style_pad_row(item, 5, 0);
        lv_obj_set_scrollable(item, false);
        lv_obj_set_clickable(item, true);
        lv_obj_add_event_cb(item, on_ava_pick, LV_EVENT_CLICKED, (void *)(intptr_t)i);

        lv_obj_t *ab = avatar_widget_create(item, (uint8_t)i, 52);
        lv_obj_set_clickable(ab, false);
        g_ava_pick_box[i] = ab;

        lv_obj_t *aname = lv_label_create(item);
        lv_label_set_text(aname, avatar_get_name((uint8_t)i));
        lv_obj_set_style_text_font(aname, font_zh_14(), 0);
        lv_obj_set_style_text_color(aname, lv_color_hex(UI_COLOR_INK_SOFT), 0);
        lv_obj_set_clickable(aname, false);
        g_ava_pick_lbl[i] = aname;

        g_ava_pick[i] = item;
    }

    lv_obj_t *brow = lv_obj_create(dlg); /* brow: 个人资料弹窗底部操作按钮栏 */
    lv_obj_set_size(brow, LV_PCT(100), 44);
    lv_obj_set_style_bg_opa(brow, LV_OPA_TRANSP, 0);
    lv_obj_set_style_border_width(brow, 0, 0);
    lv_obj_set_style_pad_all(brow, 0, 0);
    lv_obj_set_flex_flow(brow, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(brow, LV_FLEX_ALIGN_SPACE_BETWEEN, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);

    lv_obj_t *bu = lv_button_create(brow);
    lv_obj_set_size(bu, 152, 38);
    lv_obj_set_style_bg_color(bu, lv_color_hex(UI_COLOR_SURFACE), 0);
    lv_obj_set_style_border_color(bu, lv_color_hex(UI_COLOR_BORDER_DARK), 0);
    lv_obj_set_style_border_width(bu, 1, 0);
    lv_obj_set_style_radius(bu, 8, 0);
    lv_obj_set_style_shadow_width(bu, 0, 0);
    lv_obj_add_event_cb(bu, on_open_upload_modal, LV_EVENT_CLICKED, NULL);
    lv_obj_t *bul = lv_label_create(bu);
    lv_label_set_text(bul, LV_SYMBOL_UPLOAD " 上传本地图片");
    lv_obj_set_style_text_font(bul, font_zh_14(), 0);
    lv_obj_set_style_text_color(bul, lv_color_hex(UI_COLOR_INK), 0);
    lv_obj_center(bul);

    lv_obj_t *rbtns = lv_obj_create(brow);
    lv_obj_set_size(rbtns, LV_SIZE_CONTENT, LV_SIZE_CONTENT);
    lv_obj_set_style_bg_opa(rbtns, LV_OPA_TRANSP, 0);
    lv_obj_set_style_border_width(rbtns, 0, 0);
    lv_obj_set_style_pad_all(rbtns, 0, 0);
    lv_obj_set_flex_flow(rbtns, LV_FLEX_FLOW_ROW);
    lv_obj_set_style_pad_column(rbtns, 10, 0);

    lv_obj_t *bc = lv_button_create(rbtns);
    lv_obj_set_size(bc, 88, 38);
    lv_obj_set_style_bg_color(bc, lv_color_hex(UI_COLOR_SURFACE), 0);
    lv_obj_set_style_border_color(bc, lv_color_hex(UI_COLOR_BORDER_DARK), 0);
    lv_obj_set_style_border_width(bc, 1, 0);
    lv_obj_set_style_radius(bc, 8, 0);
    lv_obj_set_style_shadow_width(bc, 0, 0);
    lv_obj_add_event_cb(bc, on_close_prof_modal, LV_EVENT_CLICKED, NULL);
    lv_obj_t *bcl = lv_label_create(bc);
    lv_label_set_text(bcl, "取消");
    lv_obj_set_style_text_font(bcl, font_zh_14(), 0);
    lv_obj_set_style_text_color(bcl, lv_color_hex(UI_COLOR_INK), 0);
    lv_obj_center(bcl);

    lv_obj_t *bs = lv_button_create(rbtns);
    lv_obj_set_size(bs, 128, 38);
    lv_obj_set_style_bg_color(bs, ui_theme_primary_color(), 0);
    lv_obj_set_style_radius(bs, 8, 0);
    lv_obj_set_style_shadow_width(bs, 0, 0);
    lv_obj_add_event_cb(bs, on_save_prof_modal, LV_EVENT_CLICKED, NULL);
    lv_obj_t *bsl = lv_label_create(bs);
    lv_label_set_text(bsl, "保存并同步");
    lv_obj_set_style_text_font(bsl, font_zh_14(), 0);
    lv_obj_set_style_text_color(bsl, lv_color_hex(UI_COLOR_WHITE), 0);
    lv_obj_center(bsl);
    g_prof_save_btn = bs;

    /* 本地图片上传模态弹窗（后创建于 lv_layer_top，确保层级高于个人资料弹窗） */
    g_upload_modal = lv_obj_create(lv_layer_top());
    lv_obj_set_size(g_upload_modal, LV_PCT(100), LV_PCT(100));
    lv_obj_set_style_bg_color(g_upload_modal, lv_color_hex(0x0F172A), 0);
    lv_obj_set_style_bg_opa(g_upload_modal, LV_OPA_60, 0);
    lv_obj_set_style_border_width(g_upload_modal, 0, 0);
    lv_obj_set_scrollable(g_upload_modal, false);
    lv_obj_set_hidden(g_upload_modal, true);

    lv_obj_t *udlg = create_paper_card(g_upload_modal, 18); /* udlg: 本地图片浏览与路径导入对话框 */
    g_upload_dlg = udlg;
    lv_obj_set_size(udlg, 640, 450);
    lv_obj_center(udlg);
    lv_obj_set_style_pad_all(udlg, 20, 0);
    lv_obj_set_style_pad_row(udlg, 10, 0);
    lv_obj_set_flex_flow(udlg, LV_FLEX_FLOW_COLUMN);

    lv_obj_t *uhdr = lv_obj_create(udlg);
    lv_obj_set_size(uhdr, LV_PCT(100), 34);
    lv_obj_set_style_bg_opa(uhdr, LV_OPA_TRANSP, 0);
    lv_obj_set_style_border_width(uhdr, 0, 0);
    lv_obj_set_style_pad_all(uhdr, 0, 0);
    lv_obj_set_flex_flow(uhdr, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(uhdr, LV_FLEX_ALIGN_SPACE_BETWEEN, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);

    lv_obj_t *ut = lv_label_create(uhdr);
    lv_label_set_text(ut, LV_SYMBOL_UPLOAD " 上传本地图片作为头像（支持 JPG / PNG / BMP）");
    lv_obj_set_style_text_font(ut, font_zh_16(), 0);
    lv_obj_set_style_text_color(ut, lv_color_hex(UI_COLOR_INK), 0);

    lv_obj_t *uclose = lv_button_create(uhdr);
    lv_obj_set_size(uclose, 68, 30);
    lv_obj_set_style_bg_color(uclose, lv_color_hex(UI_COLOR_SURFACE), 0);
    lv_obj_set_style_border_color(uclose, lv_color_hex(UI_COLOR_BORDER_DARK), 0);
    lv_obj_set_style_border_width(uclose, 1, 0);
    lv_obj_set_style_radius(uclose, 8, 0);
    lv_obj_set_style_shadow_width(uclose, 0, 0);
    lv_obj_add_event_cb(uclose, on_close_upload_modal, LV_EVENT_CLICKED, NULL);
    lv_obj_t *ucl = lv_label_create(uclose);
    lv_label_set_text(ucl, "关闭");
    lv_obj_set_style_text_font(ucl, font_zh_14(), 0);
    lv_obj_set_style_text_color(ucl, lv_color_hex(UI_COLOR_INK), 0);
    lv_obj_center(ucl);

    /* 快捷目录切换栏 */
    lv_obj_t *drow = lv_obj_create(udlg); /* drow: 快捷目录切换与恢复默认操作栏 */
    lv_obj_set_size(drow, LV_PCT(100), 38);
    lv_obj_set_style_bg_opa(drow, LV_OPA_TRANSP, 0);
    lv_obj_set_style_border_width(drow, 0, 0);
    lv_obj_set_style_pad_all(drow, 0, 0);
    lv_obj_set_flex_flow(drow, LV_FLEX_FLOW_ROW);
    lv_obj_set_style_pad_column(drow, 8, 0);
    lv_obj_set_scrollable(drow, false);

    /* 区分板端与桌面端的第三项默认快捷目录名称 */
    static const char *dir_btn_names[3] = {
        LV_SYMBOL_DIRECTORY " 头像目录",
        LV_SYMBOL_DIRECTORY " 工程目录",
#if defined(IM_TARGET_RK3568)
        LV_SYMBOL_DIRECTORY " NFS共享目录"
#else
        LV_SYMBOL_DIRECTORY " 系统图片"
#endif
    };
    for (int i = 0; i < 3; i++) {
        lv_obj_t *db = lv_button_create(drow);
        lv_obj_set_size(db, 134, 34);
        lv_obj_set_style_bg_color(db, lv_color_hex(UI_COLOR_SURFACE), 0);
        lv_obj_set_style_border_color(db, lv_color_hex(UI_COLOR_BORDER), 0);
        lv_obj_set_style_border_width(db, 1, 0);
        lv_obj_set_style_radius(db, 8, 0);
        lv_obj_set_style_shadow_width(db, 0, 0);
        lv_obj_add_event_cb(db, on_upload_dir_switch, LV_EVENT_CLICKED, (void *)(intptr_t)i);
        lv_obj_t *dl = lv_label_create(db);
        lv_label_set_text(dl, dir_btn_names[i]);
        lv_obj_set_style_text_font(dl, font_zh_14(), 0);
        lv_obj_set_style_text_color(dl, lv_color_hex(UI_COLOR_INK), 0);
        lv_obj_center(dl);
    }

    lv_obj_t *rb = lv_button_create(drow);
    lv_obj_set_flex_grow(rb, 1);
    lv_obj_set_height(rb, 34);
    lv_obj_set_style_bg_color(rb, lv_color_hex(UI_COLOR_WHITE), 0);
    lv_obj_set_style_border_color(rb, lv_color_hex(UI_COLOR_RED), 0);
    lv_obj_set_style_border_width(rb, 1, 0);
    lv_obj_set_style_radius(rb, 8, 0);
    lv_obj_set_style_shadow_width(rb, 0, 0);
    lv_obj_add_event_cb(rb, on_upload_reset_builtin, LV_EVENT_CLICKED, NULL);
    lv_obj_t *rbl = lv_label_create(rb);
    lv_label_set_text(rbl, LV_SYMBOL_REFRESH " 恢复默认卡通");
    lv_obj_set_style_text_font(rbl, font_zh_14(), 0);
    lv_obj_set_style_text_color(rbl, lv_color_hex(UI_COLOR_RED), 0);
    lv_obj_center(rbl);

    g_upload_dir_lbl = lv_label_create(udlg);
    lv_label_set_text(g_upload_dir_lbl, "当前目录：assets/avatars");
    lv_obj_set_style_text_font(g_upload_dir_lbl, font_zh_14(), 0);
    lv_obj_set_style_text_color(g_upload_dir_lbl, lv_color_hex(UI_COLOR_MUTED), 0);

    g_upload_list = lv_obj_create(udlg);
    lv_obj_set_width(g_upload_list, LV_PCT(100));
    lv_obj_set_flex_grow(g_upload_list, 1);
    lv_obj_set_style_bg_color(g_upload_list, lv_color_hex(UI_COLOR_SIDEBAR), 0);
    lv_obj_set_style_border_color(g_upload_list, lv_color_hex(UI_COLOR_BORDER), 0);
    lv_obj_set_style_border_width(g_upload_list, 1, 0);
    lv_obj_set_style_radius(g_upload_list, 12, 0);
    lv_obj_set_style_pad_all(g_upload_list, 8, 0);
    lv_obj_set_style_pad_row(g_upload_list, 6, 0);
    lv_obj_set_flex_flow(g_upload_list, LV_FLEX_FLOW_COLUMN);

    /* 底部手动路径输入与导入按钮栏 */
    lv_obj_t *prow = lv_obj_create(udlg); /* prow: 手动路径输入行容器 */
    lv_obj_set_size(prow, LV_PCT(100), 42);
    lv_obj_set_style_bg_opa(prow, LV_OPA_TRANSP, 0);
    lv_obj_set_style_border_width(prow, 0, 0);
    lv_obj_set_style_pad_all(prow, 0, 0);
    lv_obj_set_flex_flow(prow, LV_FLEX_FLOW_ROW);
    lv_obj_set_style_pad_column(prow, 10, 0);
    lv_obj_set_scrollable(prow, false);

    g_upload_path_ta = lv_textarea_create(prow);
    lv_obj_set_flex_grow(g_upload_path_ta, 1);
    lv_obj_set_height(g_upload_path_ta, 40);
    lv_textarea_set_one_line(g_upload_path_ta, true);
    lv_textarea_set_placeholder_text(g_upload_path_ta, "或输入本地图片路径，如 assets/avatars/me.jpg");
    lv_obj_set_style_text_font(g_upload_path_ta, font_zh_14(), 0);
    lv_obj_set_style_bg_color(g_upload_path_ta, lv_color_hex(UI_COLOR_SURFACE), 0);
    lv_obj_set_style_border_color(g_upload_path_ta, lv_color_hex(UI_COLOR_BORDER_DARK), 0);
    lv_obj_set_style_border_width(g_upload_path_ta, 1, 0);
    lv_obj_set_style_text_color(g_upload_path_ta, lv_color_hex(UI_COLOR_INK), 0);
    lv_obj_add_event_cb(g_upload_path_ta, on_modal_ta_event, LV_EVENT_ALL, NULL);

    g_upload_import_btn = lv_button_create(prow);
    lv_obj_set_size(g_upload_import_btn, 108, 40);
    lv_obj_set_style_bg_color(g_upload_import_btn, ui_theme_primary_color(), 0);
    lv_obj_set_style_radius(g_upload_import_btn, 8, 0);
    lv_obj_set_style_shadow_width(g_upload_import_btn, 0, 0);
    lv_obj_add_event_cb(g_upload_import_btn, on_upload_manual_import, LV_EVENT_CLICKED, NULL);
    lv_obj_t *uil = lv_label_create(g_upload_import_btn);
    lv_label_set_text(uil, "路径导入");
    lv_obj_set_style_text_font(uil, font_zh_14(), 0);
    lv_obj_set_style_text_color(uil, lv_color_hex(UI_COLOR_WHITE), 0);
    lv_obj_center(uil);

    /* 弹窗共享的默认中文拼音软键盘（挂载于 lv_layer_top 底部，置于所有弹窗之上） */
    g_modal_kb = ui_pinyin_kb_create(lv_layer_top(), on_modal_kb_event, NULL);
    if (g_modal_kb) {
        lv_obj_align(ui_pinyin_kb_get_container(g_modal_kb), LV_ALIGN_BOTTOM_MID, 0, 0);
    }
}

/* ==================== 子视图跨模块桥接回调 ==================== */

/**
 * @brief  子视图回调桥接函数：切换主工作台至游戏中心页签
 */
static void bridge_switch_to_games(void) { app_ui_switch_tab(APP_TAB_GAMES); }

/**
 * @brief  子视图回调桥接函数：从聊天页发起与指定联系人的联网五子棋邀请
 * @param  acc   目标对手账号字符串
 * @param  nick  目标对手昵称字符串
 */
static void bridge_invite_gomoku(const char *acc, const char *nick)
{
    view_games_start_online_invite(acc, nick);
}

/* ==================== app_ui.h 统一对外接口实现 ==================== */

/**
 * @brief  初始化客户端原生 LVGL 主界面，构建登录页、主工作台框架及全部功能子视图
 * @param  screen    LVGL 根屏幕对象
 * @param  cbs       上层业务层注册的事件回调结构体指针
 * @param  cfg       客户端配置结构体指针（服务器地址与端口等）
 * @param  local_ip  本机当前有效 IPv4 地址字符串
 * @param  udp_port  本机 UDP 监听端口号
 */
void app_ui_init(lv_obj_t *screen, const app_ui_callbacks_t *cbs,
                 const app_config_t *cfg, const char *local_ip, uint16_t udp_port)
{
    if (cbs) g_cbs = *cbs;
    if (cfg) g_cfg = *cfg;
    if (local_ip) snprintf(g_local_ip, sizeof(g_local_ip), "%s", local_ip);
    g_udp_port = udp_port;

    /* 在创建任何视图控件前先初始化主题引擎与 64x64 位图头像资产池 */
    ui_theme_init();
    avatar_assets_init();

    lv_obj_set_style_bg_color(screen, lv_color_hex(UI_COLOR_BG), 0);

    /* 1. 创建独立登录/注册视图 */
    view_login_callbacks_t lcbs = {
        .on_login    = g_cbs.on_login,
        .on_register = g_cbs.on_register
    };
    g_login_root = view_login_create(screen, &lcbs);

    /* 2. 创建主工作台外壳（顶栏 38px + 左侧导航栏 116px + 右侧内容区） */
    g_shell_root = lv_obj_create(screen);
    lv_obj_set_size(g_shell_root, LV_PCT(100), LV_PCT(100));
    lv_obj_set_style_bg_color(g_shell_root, lv_color_hex(UI_COLOR_BG), 0);
    lv_obj_set_style_border_width(g_shell_root, 0, 0);
    lv_obj_set_style_pad_all(g_shell_root, 0, 0);
    lv_obj_set_flex_flow(g_shell_root, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_scrollable(g_shell_root, false);
    lv_obj_set_hidden(g_shell_root, true);

    /* 顶部状态栏（时间、日期与 WiFi/CPU 温度） */
    lv_obj_t *topbar = lv_obj_create(g_shell_root); /* topbar: 顶部 38px 全局状态栏容器 */
    lv_obj_set_size(topbar, LV_PCT(100), 38);
    lv_obj_set_style_bg_color(topbar, lv_color_hex(UI_COLOR_SIDEBAR), 0);
    lv_obj_set_style_border_color(topbar, lv_color_hex(UI_COLOR_BORDER), 0);
    lv_obj_set_style_border_width(topbar, 2, 0);
    lv_obj_set_style_border_side(topbar, LV_BORDER_SIDE_BOTTOM, 0);
    lv_obj_set_style_radius(topbar, 0, 0);
    lv_obj_set_style_pad_hor(topbar, 20, 0);
    lv_obj_set_flex_flow(topbar, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(topbar, LV_FLEX_ALIGN_SPACE_BETWEEN, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    lv_obj_set_scrollable(topbar, false);

    lv_obj_t *tl = lv_obj_create(topbar);
    lv_obj_set_size(tl, LV_SIZE_CONTENT, LV_SIZE_CONTENT);
    lv_obj_set_style_bg_opa(tl, LV_OPA_TRANSP, 0);
    lv_obj_set_style_border_width(tl, 0, 0);
    lv_obj_set_style_pad_all(tl, 0, 0);
    lv_obj_set_flex_flow(tl, LV_FLEX_FLOW_ROW);
    lv_obj_set_style_pad_column(tl, 12, 0);

    g_top_time = lv_label_create(tl);
    lv_obj_set_style_text_font(g_top_time, font_zh_14(), 0);
    lv_obj_set_style_text_color(g_top_time, lv_color_hex(UI_COLOR_INK), 0);
    g_top_date = lv_label_create(tl);
    lv_obj_set_style_text_font(g_top_date, font_zh_14(), 0);
    lv_obj_set_style_text_color(g_top_date, lv_color_hex(UI_COLOR_MUTED), 0);

    g_top_cpu = lv_label_create(topbar);
    lv_label_set_text(g_top_cpu, LV_SYMBOL_WIFI "   CPU 45°C");
    lv_obj_set_style_text_font(g_top_cpu, font_zh_14(), 0);
    lv_obj_set_style_text_color(g_top_cpu, lv_color_hex(UI_COLOR_INK), 0);

    /* 下半主体区域：左侧固定导航栏 + 右侧自适应内容舞台 */
    lv_obj_t *body = lv_obj_create(g_shell_root); /* body: 顶栏下方的主工作区域容器 */
    lv_obj_set_width(body, LV_PCT(100));
    lv_obj_set_flex_grow(body, 1);
    lv_obj_set_style_bg_opa(body, LV_OPA_TRANSP, 0);
    lv_obj_set_style_border_width(body, 0, 0);
    lv_obj_set_style_pad_all(body, 0, 0);
    lv_obj_set_flex_flow(body, LV_FLEX_FLOW_ROW);
    lv_obj_set_scrollable(body, false);

    lv_obj_t *sidebar = lv_obj_create(body); /* sidebar: 左侧 116px 固定宽度主导航栏 */
    lv_obj_set_size(sidebar, 116, LV_PCT(100));
    lv_obj_set_style_bg_color(sidebar, lv_color_hex(UI_COLOR_SIDEBAR), 0);
    lv_obj_set_style_border_color(sidebar, lv_color_hex(UI_COLOR_BORDER), 0);
    lv_obj_set_style_border_width(sidebar, 2, 0);
    lv_obj_set_style_border_side(sidebar, LV_BORDER_SIDE_RIGHT, 0);
    lv_obj_set_style_radius(sidebar, 0, 0);
    lv_obj_set_style_pad_hor(sidebar, 10, 0);
    lv_obj_set_style_pad_ver(sidebar, 12, 0);
    lv_obj_set_style_pad_row(sidebar, 8, 0);
    lv_obj_set_flex_flow(sidebar, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_flex_align(sidebar, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    lv_obj_set_scrollable(sidebar, false);

    /* 侧栏顶部个人头像入口（点击直接打开资料与头像编辑弹窗） */
    g_side_ava = avatar_widget_create(sidebar, 0, 48);
    lv_obj_set_clickable(g_side_ava, true);
    lv_obj_add_event_cb(g_side_ava, on_open_prof_modal, LV_EVENT_CLICKED, NULL);
    lv_obj_set_style_margin_bottom(g_side_ava, 4, 0);

    static const char *nav_labels[NAV_ITEM_CNT] = {
        LV_SYMBOL_HOME " 首页",
        LV_SYMBOL_BELL " 聊天",
        LV_SYMBOL_CHARGE " AI",
        LV_SYMBOL_PLAY " 游戏",
        LV_SYMBOL_AUDIO " 音乐",
        LV_SYMBOL_VIDEO " 视频",
        LV_SYMBOL_SETTINGS " 设置"
    };

    for (int i = 0; i < NAV_ITEM_CNT; i++) {
        lv_obj_t *b = lv_button_create(sidebar);
        lv_obj_set_size(b, LV_PCT(100), 44);
        lv_obj_set_style_radius(b, 10, 0);
        lv_obj_set_style_shadow_width(b, 0, 0);
        lv_obj_set_style_bg_color(b, lv_color_hex(UI_COLOR_SIDEBAR), 0);
        lv_obj_add_event_cb(b, on_nav_clicked, LV_EVENT_CLICKED, (void *)(intptr_t)i);
        lv_obj_t *l = lv_label_create(b);
        lv_label_set_text(l, nav_labels[i]);
        lv_obj_set_style_text_font(l, font_zh_16(), 0);
        lv_obj_set_style_text_color(l, lv_color_hex(UI_COLOR_INK), 0);
        lv_obj_center(l);
        g_nav_btns[i] = b;
    }

    /* 右侧多页面内容堆栈容器 */
    lv_obj_t *stage = lv_obj_create(body); /* stage: 右侧各业务功能面板的父级堆栈容器 */
    lv_obj_set_flex_grow(stage, 1);
    lv_obj_set_height(stage, LV_PCT(100));
    lv_obj_set_style_bg_color(stage, lv_color_hex(UI_COLOR_BG), 0);
    lv_obj_set_style_border_width(stage, 0, 0);
    lv_obj_set_style_pad_all(stage, 0, 0);
    lv_obj_set_scrollable(stage, false);

    build_home_pane(stage);

    view_chat_callbacks_t ccbs = {
        .on_select_session   = g_cbs.on_select_session,
        .on_send_message     = g_cbs.on_send_message,
        .on_clear_ai_history = g_cbs.on_clear_ai_history,
        .on_invite_gomoku    = bridge_invite_gomoku
    };
    g_pane_chat = view_chat_create(stage, &ccbs);

    view_games_callbacks_t gcbs = {
        .on_game_send           = g_cbs.on_game_send,
        .on_switch_to_games_tab = bridge_switch_to_games
    };
    g_pane_games = view_games_create(stage, &gcbs);
    g_pane_music = view_music_create(stage);
    g_pane_video = view_video_create(stage);
    build_settings_pane(stage);
    build_weather_picker();

    ui_theme_register_listener(apply_main_theme);
    app_ui_switch_tab(APP_TAB_HOME);
    apply_main_theme();

    /* 启动 1 秒周期定时器，驱动时间日期与媒体播放进度刷新 */
    lv_timer_create(clock_and_media_timer_cb, 1000, NULL);
    clock_and_media_timer_cb(NULL);
}

/**
 * @brief  隐藏主工作台并切换至登录页面（同时清理游戏和视频页运行态）
 */
void app_ui_show_login(void)
{
    if (!g_shell_active) return;
    g_shell_active = false;

    view_games_on_leave();
    view_video_on_leave();
    view_music_hide_lyrics();
    hide_weather_picker();
    view_chat_open_session(SESSION_CHATROOM, NULL);
    ui_pinyin_kb_hide(g_modal_kb);
    ui_anim_modal_hide(g_upload_modal, g_upload_dlg, 0);
    ui_anim_modal_hide(g_prof_modal, g_prof_dlg, 0);
    ui_anim_switch_pane(g_shell_root, g_login_root, 0, -24, 240);
}

/**
 * @brief  隐藏登录页面并以平滑浮入淡入动效展示主工作台，默认定位至首页仪表盘
 */
void app_ui_show_shell(void)
{
    if (g_shell_active) return;
    g_shell_active = true;

    view_login_hide_keyboard();
    g_tab_inited = false;
    app_ui_switch_tab(APP_TAB_HOME);
    ui_anim_switch_pane(g_login_root, g_shell_root, 0, 24, 240);
}

/**
 * @brief  更新登录页与首页仪表盘的服务器网络连接状态指示
 * @param  connected    当前 TCP 长连接是否在线
 * @param  status_text  展示在登录页的状态描述文本
 */
void app_ui_set_conn_state(bool connected, const char *status_text)
{
    view_login_set_conn_state(connected, status_text);
    if (g_home_net_st) {
        lv_label_set_text(g_home_net_st, connected ? "已连接" : "重连中...");
        lv_obj_set_style_text_color(g_home_net_st,
                                    lv_color_hex(connected ? UI_COLOR_GREEN : UI_COLOR_AMBER), 0);
    }
}

/**
 * @brief  设置登录/注册页面的错误或操作提示文案
 * @param  msg       待显示的提示字符串
 * @param  is_error  是否为错误类提示（决定高亮配色）
 */
void app_ui_set_login_tip(const char *msg, bool is_error)
{
    view_login_set_tip(msg, is_error);
}

/**
 * @brief  切换登录页至登录表单并自动回填账号（常用于注册成功后）
 * @param  account  待回填的用户账号字符串
 */
void app_ui_switch_to_login_form(const char *account)
{
    view_login_switch_to_login(account);
}

/**
 * @brief  更新当前登录用户资料快照，并同步刷新侧栏与设置页头像及签名显示
 * @param  self  当前登录用户信息结构体指针
 */
void app_ui_set_self_user(const user_info_t *self)
{
    if (!self) return;
    g_self_user = *self;
    if (g_set_ava_box) avatar_widget_set_id(g_set_ava_box, self->avatar_id);
    if (g_side_ava)    avatar_widget_set_id(g_side_ava, self->avatar_id);
    if (g_set_prof_sub) {
        lv_label_set_text_fmt(g_set_prof_sub, "%s  ·  %s",
                              self->nickname[0] ? self->nickname : self->account,
                              self->signature[0] ? self->signature : "暂无签名");
    }
}

static void reset_weather_readings(void)
{
    lv_label_set_text(g_home_w_badge, "天气");
    lv_label_set_text(g_home_w_temp, "--°C");
    lv_label_set_text(g_home_w_meta, "湿度 --%  |  风速 -- km/h");
}

void app_ui_set_weather_location(const weather_location_t *location)
{
    g_weather_selected = *location;
    reset_weather_readings();
    lv_label_set_text_fmt(g_home_w_desc, "%s · 等待天气", location->city);
    lv_label_set_text(g_set_w_val, location->city);
}

void app_ui_update_weather(const weather_info_t *info)
{
    if (!info) return;
    if (info->ok) {
        lv_label_set_text(g_home_w_badge, info->desc);
        lv_label_set_text_fmt(g_home_w_temp, "%.1f°C", info->temperature_c);
        lv_label_set_text_fmt(g_home_w_desc, "%s · %s", info->city, info->desc);
        lv_label_set_text_fmt(g_home_w_meta, "湿度 %d%%  |  风速 %.1f km/h", info->humidity, info->wind_speed_kmh);
        lv_label_set_text_fmt(g_set_w_val, "%s · 已更新", info->city);
    } else {
        reset_weather_readings();
        lv_label_set_text_fmt(g_home_w_desc, "%s · 刷新失败（点此重试）", info->city);
        lv_label_set_text_fmt(g_set_w_val, "%s · 获取失败", info->city);
    }
}

/**
 * @brief  刷新顶栏、首页仪表盘及设置页中的 SoC 温度、网络在线态、本机 IP 与 UDP 端口信息
 * @param  soc_temp_c  SoC 实时温度（单位：摄氏度）
 * @param  tcp_online  与服务端 TCP 长连接是否在线
 * @param  local_ip    本机当前有效 IPv4 地址字符串
 * @param  udp_port    本机实际绑定的 UDP 监听端口
 */
void app_ui_update_hw(double soc_temp_c, bool tcp_online, const char *local_ip, uint16_t udp_port)
{
    g_last_temp = soc_temp_c;
    if (local_ip) snprintf(g_local_ip, sizeof(g_local_ip), "%s", local_ip);
    g_udp_port = udp_port;

    if (g_top_cpu)      lv_label_set_text_fmt(g_top_cpu, LV_SYMBOL_WIFI "   CPU %.0f°C", soc_temp_c);
    if (g_home_cpu_lbl) lv_label_set_text_fmt(g_home_cpu_lbl, "%.0f°C", soc_temp_c);
    if (g_home_net_st) {
        lv_label_set_text(g_home_net_st, tcp_online ? "已连接" : "离线/重连");
        lv_obj_set_style_text_color(g_home_net_st,
                                    lv_color_hex(tcp_online ? UI_COLOR_GREEN : UI_COLOR_AMBER), 0);
    }
    if (g_home_net_ip)  lv_label_set_text(g_home_net_ip, g_local_ip);
    if (g_set_srv_val) {
        lv_label_set_text_fmt(g_set_srv_val, "%s:%u / UDP %u",
                              g_cfg.server_ip, g_cfg.server_port, udp_port);
    }
}

/**
 * @brief  更新在线用户列表，同步刷新聊天联系人栏与首页在线联系人头像缩略排
 * @param  users         在线用户信息数组指针
 * @param  count         在线用户总数
 * @param  self_account  当前登录用户自身账号字符串
 */
void app_ui_update_online_users(const user_info_t *users, int count, const char *self_account)
{
    view_chat_update_contacts(users, count, self_account);

    if (g_home_online_t) lv_label_set_text_fmt(g_home_online_t, "在线联系人 (%d)", count);
    if (g_home_ava_row) {
        lv_obj_clean(g_home_ava_row);
        int shown = 0; /* shown: 首页缩略排已渲染的头像计数，上限 5 个以防横向溢出 */
        for (int i = 0; i < count && shown < 5; i++) {
            avatar_widget_create(g_home_ava_row, users[i].avatar_id, 44);
            shown++;
        }
        if (count > 5) {
            lv_obj_t *more = lv_label_create(g_home_ava_row);
            lv_label_set_text(more, "...");
            lv_obj_set_style_text_font(more, font_zh_20(), 0);
            lv_obj_set_style_text_color(more, lv_color_hex(UI_COLOR_MUTED), 0);
        }
    }
}

/**
 * @brief  切换到对应聊天/AI 页签并打开指定会话
 * @param  type  目标会话类型（群聊、私聊或 AI 助手）
 * @param  peer  私聊对端用户信息（非私聊时可为 NULL）
 */
void app_ui_open_chat_session(session_type_t type, const user_info_t *peer)
{
    app_ui_switch_tab(type == SESSION_AI ? APP_TAB_AI : APP_TAB_CHAT);
    view_chat_open_session(type, peer);
}

/**
 * @brief  清空当前聊天消息列表区域
 */
void app_ui_chat_clear_messages(void) { view_chat_clear_messages(); }

/**
 * @brief  向当前聊天消息流追加一条消息气泡
 * @param  sender_name  发送者昵称
 * @param  content      消息正文文本
 * @param  is_self      是否为本机用户发送的消息（决定左右对齐样式）
 */
void app_ui_chat_append_message(const char *sender_name, const char *content, bool is_self)
{
    view_chat_append_message(sender_name, content, is_self);
}

/**
 * @brief  设置聊天页 AI 思考加载状态指示
 * @param  loading  true 显示加载提示，false 隐藏加载提示
 */
void app_ui_chat_set_loading(bool loading) { view_chat_set_loading(loading); }

/**
 * @brief  获取聊天视图当前处于激活状态的会话频道标识
 * @return 频道标识字符串（如 "chatroom"、"ai" 或对端账号）
 */
const char *app_ui_chat_current_channel(void) { return view_chat_current_channel(); }

bool app_ui_chat_is_visible(void)
{
    return g_shell_active && (g_cur_tab == APP_TAB_CHAT || g_cur_tab == APP_TAB_AI);
}

/**
 * @brief  将联机五子棋网络事件分发至游戏视图处理
 * @param  ev  包含联机对局载荷的 UI 事件结构体指针
 */
void app_ui_on_game_event(const ui_event_t *ev) { view_games_on_net_event(ev); }
