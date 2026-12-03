/**
 * @file    view_chat.c
 * @brief   双栏即时通讯与 AI 对话视图构建及交互实现
 * @details 实现置顶会话与在线好友列表渲染、气泡数量上限滑动淘汰、
 *          软键盘按需弹出收起、主题色动态换肤及五子棋对战邀请触发。
 */
#include "view_chat.h"

#include <stdio.h>
#include <string.h>
#include <time.h>

#include "avatar_assets.h"
#include "log.h"
#include "storage/font_loader.h"
#include "ui_anim.h"
#include "ui_pinyin_kb.h"
#include "ui_theme.h"

/* 左侧在线私聊联系人缓存容量上限 */
#define MAX_CHAT_PEERS 32

/* 聊天视图控件句柄及会话运行态变量 */
static view_chat_callbacks_t g_cbs;                /* g_cbs: 业务层聊天交互回调函数表 */
static lv_obj_t *g_root          = NULL;           /* g_root: 聊天视图双栏根容器 */
static lv_obj_t *g_session_list  = NULL;           /* g_session_list: 左侧可滚动会话条目列表容器 */
static lv_obj_t *g_title_lbl     = NULL;           /* g_title_lbl: 右栏顶栏当前会话标题标签 */
static lv_obj_t *g_status_lbl    = NULL;           /* g_status_lbl: 右栏顶栏会话通道/地址状态副标题 */
static lv_obj_t *g_btn_clear_ai  = NULL;           /* g_btn_clear_ai: AI 会话专属的清空记忆按钮 */
static lv_obj_t *g_btn_gomoku    = NULL;           /* g_btn_gomoku: 群聊/私聊专属的发起五子棋按钮 */
static lv_obj_t *g_btn_send      = NULL;           /* g_btn_send: 底部圆形消息发送按钮 */
static lv_obj_t *g_msg_list      = NULL;           /* g_msg_list: 右栏中部消息气泡滚动容器 */
static lv_obj_t *g_loading_row   = NULL;           /* g_loading_row: AI 异步思考中占位指示行 */
static lv_obj_t       *g_ta_input      = NULL;           /* g_ta_input: 底部单行消息输入框 */
static ui_pinyin_kb_t *g_kb            = NULL;           /* g_kb: 右栏底部默认中文拼音软键盘组件 */

/* 当前激活会话上下文 */
static session_type_t g_cur_type = SESSION_CHATROOM; /* g_cur_type: 当前会话类型 */
static char           g_cur_channel[32] = "chatroom";/* g_cur_channel: 当前会话频道标识 */
static user_info_t    g_cur_peer;                    /* g_cur_peer: 私聊模式下的对端用户资料快照 */
static session_type_t g_regular_type = SESSION_CHATROOM;
static user_info_t    g_regular_peer;

/* 在线好友联系人缓存 */
static user_info_t g_peers[MAX_CHAT_PEERS];        /* g_peers: 过滤掉本机账号后的在线好友数组 */
static int         g_peer_cnt = 0;                 /* g_peer_cnt: 当前有效在线好友数量 */
static char        g_self_acc[32] = {0};           /* g_self_acc: 本机登录账号，用于列表去重 */

/**
 * @brief  隐藏聊天底部软键盘
 */
static void hide_chat_keyboard(void)
{
    if (g_kb) ui_pinyin_kb_hide(g_kb);
}

/**
 * @brief  显示默认中文拼音软键盘并绑定输入框，同时将消息列表滚动到底部保持最新气泡可见
 */
static void show_chat_keyboard(void)
{
    if (g_kb && g_ta_input) {
        ui_pinyin_kb_show(g_kb, g_ta_input);
        if (g_msg_list) lv_obj_scroll_to_y(g_msg_list, LV_COORD_MAX, LV_ANIM_OFF);
    }
}

/**
 * @brief  向业务层派发当前激活会话的文本发送动作
 * @param  text  待发送的非空消息文本
 */
static void trigger_send_text(const char *text)
{
    if (!text || text[0] == '\0') return;
    if (g_cbs.on_send_message) {
        g_cbs.on_send_message(g_cur_channel, g_cur_type, &g_cur_peer, text);
    }
}

/**
 * @brief  发送按钮点击回调，拷贝输入框内容后清空输入框并发送消息
 * @param  e  LVGL 事件对象指针
 */
static void on_send_clicked(lv_event_t *e)
{
    (void)e;
    const char *text = lv_textarea_get_text(g_ta_input);
    if (!text || text[0] == '\0') return;
    char copy[1024]; /* copy: 清空输入框前保留的消息副本，防止指针失效 */
    snprintf(copy, sizeof(copy), "%s", text);
    lv_textarea_set_text(g_ta_input, "");
    trigger_send_text(copy);
}

/**
 * @brief  消息输入框聚焦/点击事件回调，自动唤起底部软键盘
 * @param  e  LVGL 事件对象指针
 */
static void on_input_ta_event(lv_event_t *e)
{
    lv_event_code_t code = lv_event_get_code(e);
    if (code == LV_EVENT_CLICKED || code == LV_EVENT_FOCUSED) {
        show_chat_keyboard();
    }
}

/**
 * @brief  点击消息列表空白区域时收起软键盘
 * @param  e  LVGL 事件对象指针
 */
static void on_msg_list_clicked(lv_event_t *e)
{
    if (lv_event_get_target(e) == g_msg_list) {
        hide_chat_keyboard();
    }
}

/**
 * @brief  软键盘事件回调：确认键发送并收起，取消键直接收起
 * @param  e  LVGL 事件对象指针
 */
static void on_kb_event(lv_event_t *e)
{
    lv_event_code_t code = lv_event_get_code(e);
    if (code == LV_EVENT_READY) {
        on_send_clicked(e);
        hide_chat_keyboard();
    } else if (code == LV_EVENT_CANCEL) {
        hide_chat_keyboard();
    }
}

/**
 * @brief  清空 AI 记忆按钮点击回调，清空界面气泡并通知业务层重置上下文
 * @param  e  LVGL 事件对象指针
 */
static void on_clear_ai_clicked(lv_event_t *e)
{
    (void)e;
    view_chat_clear_messages();
    if (g_cbs.on_clear_ai_history) g_cbs.on_clear_ai_history();
    view_chat_append_message("AI 助手", "已清空多轮对话上下文，开始新话题吧！", false);
}

/**
 * @brief  发起五子棋按钮点击回调，向当前私聊好友或公共聊天室发送对局邀请
 * @param  e  LVGL 事件对象指针
 */
static void on_gomoku_invite_clicked(lv_event_t *e)
{
    (void)e;
    if (!g_cbs.on_invite_gomoku) return;
    if (g_cur_type == SESSION_PRIVATE && g_cur_peer.account[0]) {
        g_cbs.on_invite_gomoku(g_cur_peer.account,
                               g_cur_peer.nickname[0] ? g_cur_peer.nickname : g_cur_peer.account);
    } else {
        g_cbs.on_invite_gomoku("chatroom", "公共聊天室");
    }
}

/**
 * @brief  左侧 AI 助手会话项点击回调
 * @param  e  LVGL 事件对象指针
 */
static void on_pick_ai(lv_event_t *e)
{
    (void)e;
    view_chat_open_session(SESSION_AI, NULL);
    if (g_cbs.on_select_session) g_cbs.on_select_session("ai", SESSION_AI, NULL);
}

/**
 * @brief  左侧公共聊天室会话项点击回调
 * @param  e  LVGL 事件对象指针
 */
static void on_pick_chatroom(lv_event_t *e)
{
    (void)e;
    view_chat_open_session(SESSION_CHATROOM, NULL);
    if (g_cbs.on_select_session) g_cbs.on_select_session("chatroom", SESSION_CHATROOM, NULL);
}

/**
 * @brief  左侧在线好友会话项点击回调，根据 user_data 索引打开私聊会话
 * @param  e  LVGL 事件对象指针（user_data 携带 g_peers 数组下标）
 */
static void on_pick_peer(lv_event_t *e)
{
    int idx = (int)(intptr_t)lv_event_get_user_data(e); /* idx: 目标好友在 g_peers 中的索引 */
    if (idx >= 0 && idx < g_peer_cnt) {
        view_chat_open_session(SESSION_PRIVATE, &g_peers[idx]);
        if (g_cbs.on_select_session) {
            g_cbs.on_select_session(g_peers[idx].account, SESSION_PRIVATE, &g_peers[idx]);
        }
    }
}

/**
 * @brief  全量重建左侧会话列表（置顶 AI 助手与公共聊天室，其后追加在线好友条目）
 */
static void rebuild_session_list(void)
{
    if (!g_session_list) return;
    lv_obj_clean(g_session_list);

    const ui_theme_preset_t *theme = ui_theme_current();

    /* 固定置顶会话元数据表 */
    struct {
        const char   *channel;
        const char   *badge;
        const char   *title;
        const char   *sub;
        lv_event_cb_t cb;
        void         *ud;
    } pinned[2] = {
        { "ai",       "AI", "AI 助手",     "DeepSeek 多轮问答", on_pick_ai,       NULL },
        { "chatroom", "群", "公共聊天室",  "TCP 多人实时群聊",  on_pick_chatroom, NULL }
    };

    for (int i = 0; i < 2; i++) {
        bool selected = (strcmp(g_cur_channel, pinned[i].channel) == 0);
        lv_obj_t *row = lv_obj_create(g_session_list);
        lv_obj_set_size(row, LV_PCT(100), 64);
        lv_obj_set_style_bg_color(row, lv_color_hex(selected ? theme->soft_bg : UI_COLOR_WHITE), 0);
        lv_obj_set_style_border_color(row, lv_color_hex(selected ? theme->primary : UI_COLOR_BORDER), 0);
        lv_obj_set_style_border_width(row, selected ? 2 : 1, 0);
        lv_obj_set_style_radius(row, 12, 0);
        lv_obj_set_style_pad_hor(row, 10, 0);
        lv_obj_set_style_pad_ver(row, 8, 0);
        lv_obj_set_flex_flow(row, LV_FLEX_FLOW_ROW);
        lv_obj_set_flex_align(row, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
        lv_obj_set_style_pad_column(row, 10, 0);
        lv_obj_set_scrollable(row, false);
        lv_obj_set_clickable(row, true);
        lv_obj_add_event_cb(row, pinned[i].cb, LV_EVENT_CLICKED, pinned[i].ud);

        lv_obj_t *ava = lv_obj_create(row);
        lv_obj_set_size(ava, 40, 40);
        lv_obj_set_style_radius(ava, LV_RADIUS_CIRCLE, 0);
        lv_obj_set_style_bg_color(ava, lv_color_hex(selected ? theme->primary : UI_COLOR_SURFACE), 0);
        lv_obj_set_style_border_color(ava, lv_color_hex(selected ? theme->primary : UI_COLOR_BORDER_DARK), 0);
        lv_obj_set_style_border_width(ava, 1, 0);
        lv_obj_set_scrollable(ava, false);
        lv_obj_set_clickable(ava, false);
        lv_obj_t *bl = lv_label_create(ava);
        lv_label_set_text(bl, pinned[i].badge);
        lv_obj_set_style_text_font(bl, font_zh_14(), 0);
        lv_obj_set_style_text_color(bl, lv_color_hex(selected ? UI_COLOR_WHITE : UI_COLOR_INK), 0);
        lv_obj_center(bl);

        lv_obj_t *mid = lv_obj_create(row);
        lv_obj_set_flex_grow(mid, 1);
        lv_obj_set_height(mid, LV_SIZE_CONTENT);
        lv_obj_set_style_bg_opa(mid, LV_OPA_TRANSP, 0);
        lv_obj_set_style_border_width(mid, 0, 0);
        lv_obj_set_style_pad_all(mid, 0, 0);
        lv_obj_set_style_pad_row(mid, 2, 0);
        lv_obj_set_flex_flow(mid, LV_FLEX_FLOW_COLUMN);
        lv_obj_set_scrollable(mid, false);
        lv_obj_set_clickable(mid, false);

        lv_obj_t *tl = lv_label_create(mid);
        lv_label_set_text(tl, pinned[i].title);
        lv_obj_set_style_text_font(tl, font_zh_16(), 0);
        lv_obj_set_style_text_color(tl, lv_color_hex(UI_COLOR_INK), 0);

        lv_obj_t *sl = lv_label_create(mid);
        lv_label_set_text(sl, pinned[i].sub);
        lv_obj_set_style_text_font(sl, font_zh_14(), 0);
        lv_obj_set_style_text_color(sl, lv_color_hex(UI_COLOR_MUTED), 0);
    }

    /* 动态渲染在线好友列表（使用圆形位图头像控件） */
    for (int i = 0; i < g_peer_cnt; i++) {
        bool selected = (strcmp(g_cur_channel, g_peers[i].account) == 0);
        lv_obj_t *row = lv_obj_create(g_session_list);
        lv_obj_set_size(row, LV_PCT(100), 64);
        lv_obj_set_style_bg_color(row, lv_color_hex(selected ? theme->soft_bg : UI_COLOR_WHITE), 0);
        lv_obj_set_style_border_color(row, lv_color_hex(selected ? theme->primary : UI_COLOR_BORDER), 0);
        lv_obj_set_style_border_width(row, selected ? 2 : 1, 0);
        lv_obj_set_style_radius(row, 12, 0);
        lv_obj_set_style_pad_hor(row, 10, 0);
        lv_obj_set_style_pad_ver(row, 8, 0);
        lv_obj_set_flex_flow(row, LV_FLEX_FLOW_ROW);
        lv_obj_set_flex_align(row, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
        lv_obj_set_style_pad_column(row, 10, 0);
        lv_obj_set_scrollable(row, false);
        lv_obj_set_clickable(row, true);
        lv_obj_add_event_cb(row, on_pick_peer, LV_EVENT_CLICKED, (void *)(intptr_t)i);

        lv_obj_t *ava = avatar_widget_create(row, g_peers[i].avatar_id, 40);
        lv_obj_set_style_border_color(ava, lv_color_hex(selected ? theme->primary : UI_COLOR_BORDER), 0);
        lv_obj_set_clickable(ava, false);

        lv_obj_t *mid = lv_obj_create(row);
        lv_obj_set_flex_grow(mid, 1);
        lv_obj_set_height(mid, LV_SIZE_CONTENT);
        lv_obj_set_style_bg_opa(mid, LV_OPA_TRANSP, 0);
        lv_obj_set_style_border_width(mid, 0, 0);
        lv_obj_set_style_pad_all(mid, 0, 0);
        lv_obj_set_style_pad_row(mid, 2, 0);
        lv_obj_set_flex_flow(mid, LV_FLEX_FLOW_COLUMN);
        lv_obj_set_scrollable(mid, false);
        lv_obj_set_clickable(mid, false);

        lv_obj_t *tl = lv_label_create(mid);
        lv_label_set_text(tl, g_peers[i].nickname[0] ? g_peers[i].nickname : g_peers[i].account);
        lv_obj_set_style_text_font(tl, font_zh_16(), 0);
        lv_obj_set_style_text_color(tl, lv_color_hex(UI_COLOR_INK), 0);

        lv_obj_t *sl = lv_label_create(mid);
        lv_label_set_text(sl, g_peers[i].signature[0] ? g_peers[i].signature : "在线 · UDP P2P");
        lv_obj_set_style_text_font(sl, font_zh_14(), 0);
        lv_obj_set_style_text_color(sl, lv_color_hex(UI_COLOR_MUTED), 0);
    }
}

/**
 * @brief  主题变更监听回调，更新按钮、输入框高亮色并重绘左侧选中会话样式
 */
static void apply_chat_theme(void)
{
    lv_color_t prim = ui_theme_primary_color();
    if (g_btn_gomoku) lv_obj_set_style_bg_color(g_btn_gomoku, prim, 0);
    if (g_btn_send)   lv_obj_set_style_bg_color(g_btn_send, prim, 0);
    if (g_ta_input)   lv_obj_set_style_border_color(g_ta_input, prim, LV_STATE_FOCUSED);
    ui_pinyin_kb_apply_theme(g_kb);
    rebuild_session_list();
}

/**
 * @brief  限制消息列表子控件数量不超过 CHAT_MAX_BUBBLES，滑动删除最早气泡以防 OOM
 */
static void enforce_bubble_limit(void)
{
    if (!g_msg_list) return;
    while (lv_obj_get_child_count(g_msg_list) >= CHAT_MAX_BUBBLES) {
        lv_obj_t *oldest = lv_obj_get_child(g_msg_list, 0);
        if (oldest == g_loading_row) {
            g_loading_row = NULL;
        }
        lv_obj_delete(oldest);
    }
}

/**
 * @brief  清空消息滚动区全部子控件并重置加载指示行指针
 */
void view_chat_clear_messages(void)
{
    if (g_msg_list) {
        lv_obj_clean(g_msg_list);
        g_loading_row = NULL;
    }
}

/**
 * @brief  向消息滚动区追加一条含发送者、本地时间与正文的消息气泡
 * @param  sender_name  发送者昵称或标识
 * @param  content      消息正文字符串
 * @param  is_self      true 为本端消息（右对齐主题色）；false 为对端消息（左对齐浅灰底）
 */
void view_chat_append_message(const char *sender_name, const char *content, bool is_self)
{
    if (!g_msg_list || !content) return;
    enforce_bubble_limit();

    lv_obj_t *row = lv_obj_create(g_msg_list); /* row: 单条消息横向对齐外层容器 */
    lv_obj_set_size(row, LV_PCT(100), LV_SIZE_CONTENT);
    lv_obj_set_style_bg_opa(row, LV_OPA_TRANSP, 0);
    lv_obj_set_style_border_width(row, 0, 0);
    lv_obj_set_style_pad_all(row, 2, 0);
    lv_obj_set_scrollable(row, false);
    lv_obj_set_flex_flow(row, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(row, is_self ? LV_FLEX_ALIGN_END : LV_FLEX_ALIGN_START,
                          LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_START);

    /* 本端气泡采用当前主题主色与白色文字，对端气泡采用浅灰底与深色文字 */
    const ui_theme_preset_t *theme = ui_theme_current();
    lv_obj_t *bubble = lv_obj_create(row); /* bubble: 圆角聊天气泡主体容器 */
    lv_obj_set_size(bubble, LV_SIZE_CONTENT, LV_SIZE_CONTENT);
    lv_obj_set_style_max_width(bubble, 470, 0);
    lv_obj_set_style_bg_color(bubble, lv_color_hex(is_self ? theme->primary : UI_COLOR_SURFACE), 0);
    lv_obj_set_style_border_color(bubble, lv_color_hex(is_self ? theme->primary : UI_COLOR_BORDER), 0);
    lv_obj_set_style_border_width(bubble, 1, 0);
    lv_obj_set_style_radius(bubble, 14, 0);
    lv_obj_set_style_pad_hor(bubble, 14, 0);
    lv_obj_set_style_pad_ver(bubble, 10, 0);
    lv_obj_set_flex_flow(bubble, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_style_pad_row(bubble, 4, 0);
    lv_obj_set_scrollable(bubble, false);

    /* 拼接发送者名称与当前时分时间戳 */
    time_t now = time(NULL);
    struct tm tmv;
    localtime_r(&now, &tmv);
    char meta[64]; /* meta: 气泡顶部元数据字符串（昵称 + HH:MM） */
    snprintf(meta, sizeof(meta), "%s  %02d:%02d",
             sender_name ? sender_name : "", tmv.tm_hour, tmv.tm_min);

    lv_obj_t *name_lbl = lv_label_create(bubble);
    lv_label_set_text(name_lbl, meta);
    lv_obj_set_style_text_font(name_lbl, font_zh_14(), 0);
    lv_obj_set_style_text_color(name_lbl, lv_color_hex(is_self ? 0xD1D5DB : UI_COLOR_MUTED), 0);

    lv_obj_t *msg_lbl = lv_label_create(bubble);
    lv_label_set_text(msg_lbl, content);
    lv_obj_set_style_text_font(msg_lbl, font_zh_16(), 0);
    lv_obj_set_style_text_color(msg_lbl, lv_color_hex(is_self ? UI_COLOR_WHITE : UI_COLOR_INK), 0);
    lv_obj_set_style_max_width(msg_lbl, 436, 0);
    lv_label_set_long_mode(msg_lbl, LV_LABEL_LONG_MODE_WRAP);

    lv_obj_scroll_to_y(g_msg_list, LV_COORD_MAX, LV_ANIM_ON);
}

/**
 * @brief  创建或移除 AI 思考中的旋转加载提示行
 * @param  loading  true 显示加载行（幂等）；false 删除现有加载行
 */
void view_chat_set_loading(bool loading)
{
    if (!g_msg_list) return;
    if (!loading) {
        if (g_loading_row && lv_obj_is_valid(g_loading_row)) {
            lv_obj_delete(g_loading_row);
        }
        g_loading_row = NULL;
        return;
    }
    if (g_loading_row && lv_obj_is_valid(g_loading_row)) return;

    g_loading_row = lv_obj_create(g_msg_list);
    lv_obj_set_size(g_loading_row, LV_PCT(100), LV_SIZE_CONTENT);
    lv_obj_set_style_bg_opa(g_loading_row, LV_OPA_TRANSP, 0);
    lv_obj_set_style_border_width(g_loading_row, 0, 0);
    lv_obj_set_style_pad_all(g_loading_row, 6, 0);
    lv_obj_set_flex_flow(g_loading_row, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(g_loading_row, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    lv_obj_set_style_pad_column(g_loading_row, 10, 0);
    lv_obj_set_scrollable(g_loading_row, false);

    lv_obj_t *sp = lv_spinner_create(g_loading_row);
    lv_obj_set_size(sp, 22, 22);

    lv_obj_t *lbl = lv_label_create(g_loading_row);
    lv_label_set_text(lbl, "AI 正在思考中...");
    lv_obj_set_style_text_font(lbl, font_zh_14(), 0);
    lv_obj_set_style_text_color(lbl, lv_color_hex(UI_COLOR_MUTED), 0);

    lv_obj_scroll_to_y(g_msg_list, LV_COORD_MAX, LV_ANIM_ON);
}

/**
 * @brief  构建双栏聊天主界面（左侧会话列表 + 右侧消息区、输入栏及软键盘）
 * @param  parent  父容器对象指针
 * @param  cbs     聊天业务回调结构体指针
 * @return 聊天视图根对象指针
 */
lv_obj_t *view_chat_create(lv_obj_t *parent, const view_chat_callbacks_t *cbs)
{
    if (cbs) g_cbs = *cbs;

    g_root = lv_obj_create(parent);
    lv_obj_set_size(g_root, LV_PCT(100), LV_PCT(100));
    lv_obj_set_style_bg_color(g_root, lv_color_hex(UI_COLOR_WHITE), 0);
    lv_obj_set_style_border_width(g_root, 0, 0);
    lv_obj_set_style_pad_all(g_root, 0, 0);
    lv_obj_set_flex_flow(g_root, LV_FLEX_FLOW_ROW);
    lv_obj_set_scrollable(g_root, false);

    /* 左栏：固定 250px 宽度的会话列表区 */
    lv_obj_t *left_pane = lv_obj_create(g_root);
    lv_obj_set_size(left_pane, 250, LV_PCT(100));
    lv_obj_set_style_bg_color(left_pane, lv_color_hex(UI_COLOR_SIDEBAR), 0);
    lv_obj_set_style_border_color(left_pane, lv_color_hex(UI_COLOR_BORDER), 0);
    lv_obj_set_style_border_width(left_pane, 2, 0);
    lv_obj_set_style_border_side(left_pane, LV_BORDER_SIDE_RIGHT, 0);
    lv_obj_set_style_radius(left_pane, 0, 0);
    lv_obj_set_style_pad_all(left_pane, 12, 0);
    lv_obj_set_style_pad_row(left_pane, 10, 0);
    lv_obj_set_flex_flow(left_pane, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_scrollable(left_pane, false);

    lv_obj_t *lhdr = lv_obj_create(left_pane);
    lv_obj_set_size(lhdr, LV_PCT(100), 32);
    lv_obj_set_style_bg_opa(lhdr, LV_OPA_TRANSP, 0);
    lv_obj_set_style_border_width(lhdr, 0, 0);
    lv_obj_set_style_pad_all(lhdr, 0, 0);
    lv_obj_set_flex_flow(lhdr, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(lhdr, LV_FLEX_ALIGN_SPACE_BETWEEN, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);

    lv_obj_t *ltitle = lv_label_create(lhdr);
    lv_label_set_text(ltitle, "会话");
    lv_obj_set_style_text_font(ltitle, font_zh_20(), 0);
    lv_obj_set_style_text_color(ltitle, lv_color_hex(UI_COLOR_INK), 0);

    lv_obj_t *licon = lv_label_create(lhdr);
    lv_label_set_text(licon, LV_SYMBOL_LIST);
    lv_obj_set_style_text_color(licon, lv_color_hex(UI_COLOR_MUTED), 0);

    g_session_list = lv_obj_create(left_pane);
    lv_obj_set_width(g_session_list, LV_PCT(100));
    lv_obj_set_flex_grow(g_session_list, 1);
    lv_obj_set_style_bg_opa(g_session_list, LV_OPA_TRANSP, 0);
    lv_obj_set_style_border_width(g_session_list, 0, 0);
    lv_obj_set_style_pad_all(g_session_list, 0, 0);
    lv_obj_set_style_pad_row(g_session_list, 6, 0);
    lv_obj_set_flex_flow(g_session_list, LV_FLEX_FLOW_COLUMN);

    /* 右栏：自适应剩余宽度的对话主窗口 */
    lv_obj_t *right_pane = lv_obj_create(g_root);
    lv_obj_set_flex_grow(right_pane, 1);
    lv_obj_set_height(right_pane, LV_PCT(100));
    lv_obj_set_style_bg_color(right_pane, lv_color_hex(UI_COLOR_WHITE), 0);
    lv_obj_set_style_border_width(right_pane, 0, 0);
    lv_obj_set_style_radius(right_pane, 0, 0);
    lv_obj_set_style_pad_all(right_pane, 0, 0);
    lv_obj_set_flex_flow(right_pane, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_scrollable(right_pane, false);

    /* 右栏顶栏：会话标题、连接描述及快捷功能按钮 */
    lv_obj_t *rhdr = lv_obj_create(right_pane);
    lv_obj_set_size(rhdr, LV_PCT(100), 58);
    lv_obj_set_style_bg_color(rhdr, lv_color_hex(UI_COLOR_WHITE), 0);
    lv_obj_set_style_border_color(rhdr, lv_color_hex(UI_COLOR_BORDER), 0);
    lv_obj_set_style_border_width(rhdr, 1, 0);
    lv_obj_set_style_border_side(rhdr, LV_BORDER_SIDE_BOTTOM, 0);
    lv_obj_set_style_radius(rhdr, 0, 0);
    lv_obj_set_style_pad_hor(rhdr, 18, 0);
    lv_obj_set_flex_flow(rhdr, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(rhdr, LV_FLEX_ALIGN_SPACE_BETWEEN, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    lv_obj_set_scrollable(rhdr, false);

    lv_obj_t *title_col = lv_obj_create(rhdr);
    lv_obj_set_size(title_col, LV_SIZE_CONTENT, LV_SIZE_CONTENT);
    lv_obj_set_style_bg_opa(title_col, LV_OPA_TRANSP, 0);
    lv_obj_set_style_border_width(title_col, 0, 0);
    lv_obj_set_style_pad_all(title_col, 0, 0);
    lv_obj_set_style_pad_row(title_col, 2, 0);
    lv_obj_set_flex_flow(title_col, LV_FLEX_FLOW_COLUMN);

    g_title_lbl = lv_label_create(title_col);
    lv_label_set_text(g_title_lbl, "公共聊天室");
    lv_obj_set_style_text_font(g_title_lbl, font_zh_16(), 0);
    lv_obj_set_style_text_color(g_title_lbl, lv_color_hex(UI_COLOR_INK), 0);

    g_status_lbl = lv_label_create(title_col);
    lv_label_set_text(g_status_lbl, "在线 · TCP 广播群聊");
    lv_obj_set_style_text_font(g_status_lbl, font_zh_14(), 0);
    lv_obj_set_style_text_color(g_status_lbl, lv_color_hex(UI_COLOR_MUTED), 0);

    lv_obj_t *act_row = lv_obj_create(rhdr);
    lv_obj_set_size(act_row, LV_SIZE_CONTENT, LV_SIZE_CONTENT);
    lv_obj_set_style_bg_opa(act_row, LV_OPA_TRANSP, 0);
    lv_obj_set_style_border_width(act_row, 0, 0);
    lv_obj_set_style_pad_all(act_row, 0, 0);
    lv_obj_set_flex_flow(act_row, LV_FLEX_FLOW_ROW);
    lv_obj_set_style_pad_column(act_row, 8, 0);

    g_btn_gomoku = lv_button_create(act_row);
    lv_obj_set_size(g_btn_gomoku, 108, 32);
    lv_obj_set_style_bg_color(g_btn_gomoku, lv_color_hex(UI_COLOR_INK), 0);
    lv_obj_set_style_radius(g_btn_gomoku, 16, 0);
    lv_obj_set_style_shadow_width(g_btn_gomoku, 0, 0);
    lv_obj_add_event_cb(g_btn_gomoku, on_gomoku_invite_clicked, LV_EVENT_CLICKED, NULL);
    lv_obj_t *lg = lv_label_create(g_btn_gomoku);
    lv_label_set_text(lg, "发起五子棋");
    lv_obj_set_style_text_font(lg, font_zh_14(), 0);
    lv_obj_set_style_text_color(lg, lv_color_hex(UI_COLOR_WHITE), 0);
    lv_obj_center(lg);

    g_btn_clear_ai = lv_button_create(act_row);
    lv_obj_set_size(g_btn_clear_ai, 92, 32);
    lv_obj_set_style_bg_color(g_btn_clear_ai, lv_color_hex(UI_COLOR_SURFACE), 0);
    lv_obj_set_style_border_color(g_btn_clear_ai, lv_color_hex(UI_COLOR_BORDER_DARK), 0);
    lv_obj_set_style_border_width(g_btn_clear_ai, 1, 0);
    lv_obj_set_style_radius(g_btn_clear_ai, 16, 0);
    lv_obj_set_style_shadow_width(g_btn_clear_ai, 0, 0);
    lv_obj_add_event_cb(g_btn_clear_ai, on_clear_ai_clicked, LV_EVENT_CLICKED, NULL);
    lv_obj_set_hidden(g_btn_clear_ai, true);
    lv_obj_t *lc = lv_label_create(g_btn_clear_ai);
    lv_label_set_text(lc, "清空记忆");
    lv_obj_set_style_text_font(lc, font_zh_14(), 0);
    lv_obj_set_style_text_color(lc, lv_color_hex(UI_COLOR_INK), 0);
    lv_obj_center(lc);

    /* 中部消息气泡垂直滚动区 */
    g_msg_list = lv_obj_create(right_pane);
    lv_obj_set_width(g_msg_list, LV_PCT(100));
    lv_obj_set_flex_grow(g_msg_list, 1);
    lv_obj_set_style_bg_color(g_msg_list, lv_color_hex(UI_COLOR_WHITE), 0);
    lv_obj_set_style_border_width(g_msg_list, 0, 0);
    lv_obj_set_style_pad_hor(g_msg_list, 16, 0);
    lv_obj_set_style_pad_ver(g_msg_list, 12, 0);
    lv_obj_set_style_pad_row(g_msg_list, 10, 0);
    lv_obj_set_flex_flow(g_msg_list, LV_FLEX_FLOW_COLUMN);
    lv_obj_add_event_cb(g_msg_list, on_msg_list_clicked, LV_EVENT_CLICKED, NULL);

    /* 底部消息输入栏与圆形发送按钮 */
    lv_obj_t *ibar = lv_obj_create(right_pane);
    lv_obj_set_size(ibar, LV_PCT(100), 60);
    lv_obj_set_style_bg_color(ibar, lv_color_hex(UI_COLOR_WHITE), 0);
    lv_obj_set_style_border_color(ibar, lv_color_hex(UI_COLOR_BORDER), 0);
    lv_obj_set_style_border_width(ibar, 1, 0);
    lv_obj_set_style_border_side(ibar, LV_BORDER_SIDE_TOP, 0);
    lv_obj_set_style_radius(ibar, 0, 0);
    lv_obj_set_style_pad_hor(ibar, 14, 0);
    lv_obj_set_flex_flow(ibar, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(ibar, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    lv_obj_set_style_pad_column(ibar, 10, 0);
    lv_obj_set_scrollable(ibar, false);

    g_ta_input = lv_textarea_create(ibar);
    lv_obj_set_flex_grow(g_ta_input, 1);
    lv_obj_set_height(g_ta_input, 42);
    lv_textarea_set_one_line(g_ta_input, true);
    lv_textarea_set_placeholder_text(g_ta_input, "输入消息...");
    lv_obj_set_style_text_font(g_ta_input, font_zh_16(), 0);
    lv_obj_set_style_bg_color(g_ta_input, lv_color_hex(UI_COLOR_SURFACE), 0);
    lv_obj_set_style_text_color(g_ta_input, lv_color_hex(UI_COLOR_INK), 0);
    lv_obj_set_style_border_color(g_ta_input, lv_color_hex(UI_COLOR_BORDER_DARK), 0);
    lv_obj_set_style_border_width(g_ta_input, 1, 0);
    lv_obj_set_style_radius(g_ta_input, 21, 0);
    lv_obj_add_event_cb(g_ta_input, on_input_ta_event, LV_EVENT_ALL, NULL);

    g_btn_send = lv_button_create(ibar);
    lv_obj_set_size(g_btn_send, 42, 42);
    lv_obj_set_style_bg_color(g_btn_send, ui_theme_primary_color(), 0);
    lv_obj_set_style_radius(g_btn_send, LV_RADIUS_CIRCLE, 0);
    lv_obj_set_style_shadow_width(g_btn_send, 0, 0);
    lv_obj_add_event_cb(g_btn_send, on_send_clicked, LV_EVENT_CLICKED, NULL);
    lv_obj_t *ls = lv_label_create(g_btn_send);
    lv_label_set_text(ls, LV_SYMBOL_RIGHT);
    lv_obj_set_style_text_color(ls, lv_color_hex(UI_COLOR_WHITE), 0);
    lv_obj_center(ls);

    /* 底部嵌入式默认中文拼音软键盘（初始隐藏，聚焦输入框时按需展开） */
    g_kb = ui_pinyin_kb_create(right_pane, on_kb_event, NULL);

    apply_chat_theme();
    ui_theme_register_listener(apply_chat_theme);
    return g_root;
}

static void refresh_private_peer(user_info_t *peer)
{
    for (int i = 0; i < g_peer_cnt; i++) {
        if (strcmp(peer->account, g_peers[i].account) == 0) {
            *peer = g_peers[i];
            return;
        }
    }

    /* 保留当前私聊身份和历史，清除离线前的地址以免继续发往旧端口。 */
    peer->ip[0] = '\0';
    peer->udp_port = 0;
    peer->is_online = 0;
}

static void update_private_header(void)
{
    lv_label_set_text(g_title_lbl, g_cur_peer.nickname[0] ? g_cur_peer.nickname : g_cur_peer.account);
    if (!g_cur_peer.is_online) {
        lv_label_set_text(g_status_lbl, "对方离线");
    } else if (!g_cur_peer.ip[0] || g_cur_peer.udp_port == 0) {
        lv_label_set_text(g_status_lbl, "在线 · TCP 服务端中转");
    } else {
        lv_label_set_text_fmt(g_status_lbl, "在线 · UDP P2P %s:%u", g_cur_peer.ip, g_cur_peer.udp_port);
    }
}

/**
 * @brief  同步最新在线用户快照并重建左侧好友会话列表
 * @param  users         在线用户数组指针
 * @param  count         在线用户条目数量
 * @param  self_account  本机账号，列表中予以跳过
 */
void view_chat_update_contacts(const user_info_t *users, int count, const char *self_account)
{
    snprintf(g_self_acc, sizeof(g_self_acc), "%s", self_account ? self_account : "");
    g_peer_cnt = 0;
    for (int i = 0; i < count && g_peer_cnt < MAX_CHAT_PEERS; i++) {
        if (g_self_acc[0] && strcmp(users[i].account, g_self_acc) == 0) continue;
        g_peers[g_peer_cnt++] = users[i];
    }
    if (g_cur_type == SESSION_PRIVATE) {
        refresh_private_peer(&g_cur_peer);
        update_private_header();
    }
    if (g_regular_type == SESSION_PRIVATE) refresh_private_peer(&g_regular_peer);
    rebuild_session_list();
}

/**
 * @brief  切换当前对话窗口至目标会话并更新顶栏状态与操作按钮可见性
 * @param  type  目标会话类型（AI / 群聊 / 私聊）
 * @param  peer  私聊模式下的对端用户资料（非私聊模式传 NULL）
 */
void view_chat_open_session(session_type_t type, const user_info_t *peer)
{
    g_cur_type = type;
    memset(&g_cur_peer, 0, sizeof(g_cur_peer));
    view_chat_clear_messages();
    hide_chat_keyboard();
    if (g_msg_list) ui_anim_enter(g_msg_list, 20, 0, 180);

    if (type == SESSION_AI) {
        snprintf(g_cur_channel, sizeof(g_cur_channel), "ai");
        lv_label_set_text(g_title_lbl, "AI 智能助手");
        lv_label_set_text(g_status_lbl, "DeepSeek · 多轮上下文在线");
        lv_obj_set_hidden(g_btn_clear_ai, false);
        lv_obj_set_hidden(g_btn_gomoku, true);
    } else if (type == SESSION_CHATROOM) {
        snprintf(g_cur_channel, sizeof(g_cur_channel), "chatroom");
        lv_label_set_text(g_title_lbl, "公共聊天室");
        lv_label_set_text(g_status_lbl, "在线 · TCP 多人广播群聊");
        lv_obj_set_hidden(g_btn_clear_ai, true);
        lv_obj_set_hidden(g_btn_gomoku, false);
    } else if (peer) {
        g_cur_peer = *peer;
        snprintf(g_cur_channel, sizeof(g_cur_channel), "%s", peer->account);
        update_private_header();
        lv_obj_set_hidden(g_btn_clear_ai, true);
        lv_obj_set_hidden(g_btn_gomoku, false);
    }
    if (type != SESSION_AI) {
        g_regular_type = type;
        g_regular_peer = g_cur_peer;
    }
    rebuild_session_list();
}

void view_chat_resume_regular_session(void)
{
    if (g_cur_type != SESSION_AI) return;
    const user_info_t *peer = g_regular_type == SESSION_PRIVATE ? &g_regular_peer : NULL;
    view_chat_open_session(g_regular_type, peer);
    if (g_cbs.on_select_session) g_cbs.on_select_session(g_cur_channel, g_cur_type, peer);
}

/**
 * @brief  返回当前激活会话的频道标识符字符串
 * @return 当前频道名只读字符串指针
 */
const char *view_chat_current_channel(void)
{
    return g_cur_channel;
}
