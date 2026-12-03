/**
 * @file    view_media.c
 * @brief   本地音视频播放视图与全屏影院控制逻辑实现
 * @details 负责本地音乐列表播放与 1024x600 全屏影院视频播放界面，视频区与 mplayer fbdev2 居中视口严格对齐。
 */

#include "view_media.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "media/media_player.h"
#include "storage/font_loader.h"
#include "ui_anim.h"
#include "ui_manager.h"
#include "ui_theme.h"
#include "view_lyrics.h"

/* ================= 本地音乐状态与控件句柄 ================= */
static media_item_t g_music_items[MEDIA_MAX_FILES]; /* g_music_items: 本地音乐目录扫描结果数组 */
static int          g_music_cnt      = 0;           /* g_music_cnt: 当前有效音频文件总数 */
static int          g_music_cur      = 0;           /* g_music_cur: 当前选中/播放的音频下标 */
static bool         g_music_loop     = true;        /* g_music_loop: 列表循环播放开关（true=播完自动切下一首） */
static bool         g_music_shuffle  = false;       /* g_music_shuffle: 随机播放开关 */
static lv_obj_t    *g_music_hdr_lbl  = NULL;        /* g_music_hdr_lbl: 左侧歌曲列表顶部计数标题标签 */
static lv_obj_t    *g_music_list     = NULL;        /* g_music_list: 左侧可滚动歌曲列表容器 */
static lv_obj_t    *g_music_title    = NULL;        /* g_music_title: 右侧播放器主歌名标签 */
static lv_obj_t    *g_music_sub      = NULL;        /* g_music_sub: 右侧播放器副标题/文件名标签 */
static lv_obj_t    *g_music_lrc_line = NULL;        /* g_music_lrc_line: 普通音乐页当前同步歌词单行预览标签 */
static lv_obj_t    *g_music_lrc_btn  = NULL;        /* g_music_lrc_btn: 「全屏歌词」入口按钮（随主题主色换肤） */
static lv_obj_t    *g_music_slider   = NULL;        /* g_music_slider: 音频播放进度滑条控件 */
static lv_obj_t    *g_music_t_cur    = NULL;        /* g_music_t_cur: 已播放时长标签（MM:SS） */
static lv_obj_t    *g_music_t_tot    = NULL;        /* g_music_t_tot: 当前曲目总时长标签（MM:SS） */
static lv_obj_t    *g_music_play_lbl = NULL;        /* g_music_play_lbl: 播放/暂停圆形主按钮内部图标标签 */
static lv_obj_t    *g_music_cover    = NULL;        /* g_music_cover: 音乐封面容器（随主题主色换肤） */
static lv_obj_t    *g_music_play_btn = NULL;        /* g_music_play_btn: 播放/暂停主控按钮（随主题主色换肤） */

/* ================= 本地视频状态与入口页控件句柄 ================= */
static media_item_t g_video_items[MEDIA_MAX_FILES]; /* g_video_items: 本地视频目录扫描结果数组 */
static int          g_video_cnt       = 0;          /* g_video_cnt: 当前有效视频文件总数 */
static int          g_video_cur       = 0;          /* g_video_cur: 当前选中/播放的视频下标 */
static bool         g_video_fullscreen = false;     /* g_video_fullscreen: 是否处于 1024x600 全屏影院播放态 */
static bool         g_fs_paused_by_drawer = false;  /* g_fs_paused_by_drawer: 标记视频是否因展开选集抽屉而被临时暂停 */
static lv_obj_t    *g_video_hdr_lbl   = NULL;       /* g_video_hdr_lbl: 右侧视频列表计数标题标签 */
static lv_obj_t    *g_video_list      = NULL;       /* g_video_list: 右侧视频列表容器 */
static lv_obj_t    *g_video_stage     = NULL;       /* g_video_stage: 左侧全屏影院入口预览卡片 */
static lv_obj_t    *g_video_stage_lb  = NULL;       /* g_video_stage_lb: 预览卡中显示当前选中视频名的标签 */
static lv_obj_t    *g_video_enter_btn = NULL;       /* g_video_enter_btn: 「进入全屏播放」主题主色按钮 */

/* ================= 全屏影院浮层控件句柄 (60px 顶栏 + 1024x480 视频区 + 60px 底栏) ================= */
static lv_obj_t    *g_fs_overlay      = NULL;       /* g_fs_overlay: 挂载于 lv_layer_top 的 1024x600 全屏黑底浮层 */
static lv_obj_t    *g_fs_viewport     = NULL;       /* g_fs_viewport: 中央 1024x480 视频显示视口占位区（y=60..540） */
static lv_obj_t    *g_fs_vp_lbl       = NULL;       /* g_fs_vp_lbl: 视口中央暂停/停止状态提示标签 */
static lv_obj_t    *g_fs_title_lbl    = NULL;       /* g_fs_title_lbl: 顶栏当前播放视频文件名标签 */
static lv_obj_t    *g_fs_state_lbl    = NULL;       /* g_fs_state_lbl: 顶栏播放状态文本标签（播放中/已暂停/已停止） */
static lv_obj_t    *g_fs_play_btn     = NULL;       /* g_fs_play_btn: 底栏播放/暂停主控按钮 */
static lv_obj_t    *g_fs_play_lbl     = NULL;       /* g_fs_play_lbl: 底栏播放/暂停按钮图标标签 */
static lv_obj_t    *g_fs_time_lbl     = NULL;       /* g_fs_time_lbl: 底栏已播放时长标签（MM:SS） */
static lv_obj_t    *g_fs_slider       = NULL;       /* g_fs_slider: 底栏播放进度指示滑条 */
static lv_obj_t    *g_fs_drawer       = NULL;       /* g_fs_drawer: 右侧滑出式全屏选集抽屉容器（320x480） */
static lv_obj_t    *g_fs_drawer_list  = NULL;       /* g_fs_drawer_list: 选集抽屉内部可滚动视频条目容器 */
static bool         g_media_theme_reg = false;      /* g_media_theme_reg: 音视频模块主题监听器防重复注册标志 */

/* 内部列表重建函数前向声明 */
static void rebuild_music_list(void);
static void rebuild_video_list(void);
static void rebuild_fs_drawer_list(void);

/**
 * @brief  全局主题变更监听器，同步刷新音视频页面强调色控件及列表选中态样式
 */
static void apply_media_theme(void)
{
    const ui_theme_preset_t *th = ui_theme_current();
    if (g_music_cover) {
        lv_obj_set_style_bg_color(g_music_cover, lv_color_hex(th->primary), 0);
    }
    if (g_music_play_btn) {
        lv_obj_set_style_bg_color(g_music_play_btn, lv_color_hex(th->primary), 0);
        lv_obj_set_style_bg_color(g_music_play_btn, lv_color_hex(th->primary_press), LV_STATE_PRESSED);
    }
    if (g_music_lrc_btn) {
        lv_obj_set_style_bg_color(g_music_lrc_btn, lv_color_hex(th->soft_bg), 0);
        lv_obj_set_style_border_color(g_music_lrc_btn, lv_color_hex(th->primary), 0);
        lv_obj_t *lbl = lv_obj_get_child(g_music_lrc_btn, 0);
        if (lbl) lv_obj_set_style_text_color(lbl, lv_color_hex(th->primary), 0);
    }
    if (g_music_lrc_line) {
        lv_obj_set_style_text_color(g_music_lrc_line, lv_color_hex(th->primary), 0);
    }
    if (g_music_slider) {
        lv_obj_set_style_bg_color(g_music_slider, lv_color_hex(th->primary), LV_PART_INDICATOR);
        lv_obj_set_style_bg_color(g_music_slider, lv_color_hex(th->primary), LV_PART_KNOB);
    }
    if (g_video_enter_btn) {
        lv_obj_set_style_bg_color(g_video_enter_btn, lv_color_hex(th->primary), 0);
        lv_obj_set_style_bg_color(g_video_enter_btn, lv_color_hex(th->primary_press), LV_STATE_PRESSED);
    }
    if (g_fs_play_btn) {
        lv_obj_set_style_bg_color(g_fs_play_btn, lv_color_hex(th->primary), 0);
        lv_obj_set_style_bg_color(g_fs_play_btn, lv_color_hex(th->primary_press), LV_STATE_PRESSED);
    }
    if (g_fs_slider) {
        lv_obj_set_style_bg_color(g_fs_slider, lv_color_hex(th->primary), LV_PART_INDICATOR);
        lv_obj_set_style_bg_color(g_fs_slider, lv_color_hex(th->primary), LV_PART_KNOB);
    }
    rebuild_music_list();
    rebuild_video_list();
    rebuild_fs_drawer_list();
}

/**
 * @brief  将秒数格式化为 "MM:SS" 字符串
 * @param  sec  待格式化秒数（负值自动钳位为 0）
 * @param  buf  输出字符串缓冲区
 * @param  sz   输出缓冲区字节大小
 */
static void fmt_mmss(int sec, char *buf, size_t sz)
{
    if (sec < 0) sec = 0;
    snprintf(buf, sz, "%02d:%02d", sec / 60, sec % 60);
}

/* ---------------- 音乐列表与播放逻辑 ---------------- */

/**
 * @brief  播放指定索引的本地音频文件（支持首尾回绕），并同步刷新播放器信息与列表高亮
 * @param  idx  目标曲目在 g_music_items 中的索引
 */
static void play_music_index(int idx)
{
    if (g_music_cnt <= 0) {
        ui_show_toast("assets/music/ 暂无音频文件", true);
        return;
    }
    if (idx < 0) idx = g_music_cnt - 1;
    if (idx >= g_music_cnt) idx = 0;
    g_music_cur = idx;

    if (media_music_play(g_music_items[idx].path) == 0) {
        lv_label_set_text(g_music_title, g_music_items[idx].name);
        lv_label_set_text_fmt(g_music_sub, "本地音频 · %s", g_music_items[idx].filename);
        lv_label_set_text(g_music_play_lbl, LV_SYMBOL_PAUSE);
        char tot[16]; /* tot: 总时长格式化字符串缓存 */
        fmt_mmss(g_music_items[idx].duration_sec, tot, sizeof(tot));
        lv_label_set_text(g_music_t_tot, tot);
        lv_slider_set_range(g_music_slider, 0, g_music_items[idx].duration_sec > 0 ? g_music_items[idx].duration_sec : 100);
        lv_slider_set_value(g_music_slider, 0, LV_ANIM_OFF);
        view_lyrics_load_track(&g_music_items[idx], idx);
        view_lyrics_sync_controls(MEDIA_STATE_PLAYING, g_music_loop, g_music_shuffle);
    } else {
        ui_show_toast("播放音频失败，请确认系统音频设备可用", true);
        view_lyrics_sync_controls(MEDIA_STATE_STOPPED, g_music_loop, g_music_shuffle);
    }
    rebuild_music_list();
}

/**
 * @brief  计算下一首待播曲目下标（支持顺序与随机模式）
 */
static int pick_next_music_index(void)
{
    if (g_music_cnt <= 1) return 0;
    if (!g_music_shuffle) return (g_music_cur + 1) % g_music_cnt;
    int next = rand() % g_music_cnt;
    if (next == g_music_cur) next = (next + 1) % g_music_cnt;
    return next;
}

/**
 * @brief  打开 1024x600 全屏沉浸式歌词界面（若未加载过曲目则先绑定当前曲目）
 */
static void open_fullscreen_lyrics(lv_event_t *e)
{
    (void)e;
    if (g_music_cnt <= 0) {
        ui_show_toast("assets/music/ 暂无音频文件", true);
        return;
    }
    if (media_music_get_state() == MEDIA_STATE_STOPPED) {
        view_lyrics_load_track(&g_music_items[g_music_cur], g_music_cur);
    }
    view_lyrics_sync_controls(media_music_get_state(), g_music_loop, g_music_shuffle);
    view_lyrics_show();
}

/**
 * @brief  音乐列表条目点击回调
 * @param  e  LVGL 事件对象，user_data 携带被点击曲目下标
 */
static void on_music_item_clicked(lv_event_t *e)
{
    int idx = (int)(intptr_t)lv_event_get_user_data(e);
    play_music_index(idx);
}

/**
 * @brief  音乐播放/暂停主按钮点击回调，停止态下启动当前曲目，播放/暂停态下切换暂停状态
 * @param  e  LVGL 事件对象（未使用）
 */
static void on_music_play_pause(lv_event_t *e)
{
    (void)e;
    media_state_t st = media_music_get_state();
    if (st == MEDIA_STATE_STOPPED) {
        play_music_index(g_music_cur);
    } else {
        media_music_toggle_pause();
        st = media_music_get_state();
        lv_label_set_text(g_music_play_lbl, st == MEDIA_STATE_PLAYING ? LV_SYMBOL_PAUSE : LV_SYMBOL_PLAY);
        view_lyrics_sync_controls(st, g_music_loop, g_music_shuffle);
    }
}

/**
 * @brief  切换上一首本地音乐按钮回调
 * @param  e  LVGL 事件对象（未使用）
 */
static void on_music_prev(lv_event_t *e) { (void)e; play_music_index(g_music_cur - 1); }

/**
 * @brief  切换下一首本地音乐按钮回调
 * @param  e  LVGL 事件对象（未使用）
 */
static void on_music_next(lv_event_t *e) { (void)e; play_music_index(pick_next_music_index()); }

/**
 * @brief  停止音乐播放按钮回调，终止后端音频进程并复位进度条与时间标签
 * @param  e  LVGL 事件对象（未使用）
 */
static void on_music_stop(lv_event_t *e)
{
    (void)e;
    media_music_stop();
    lv_label_set_text(g_music_play_lbl, LV_SYMBOL_PLAY);
    lv_slider_set_value(g_music_slider, 0, LV_ANIM_OFF);
    lv_label_set_text(g_music_t_cur, "00:00");
    view_lyrics_sync_controls(MEDIA_STATE_STOPPED, g_music_loop, g_music_shuffle);
}

/**
 * @brief  切换列表循环模式按钮回调
 * @param  e  LVGL 事件对象（未使用）
 */
static void on_music_loop(lv_event_t *e)
{
    (void)e;
    g_music_loop = !g_music_loop;
    view_lyrics_sync_controls(media_music_get_state(), g_music_loop, g_music_shuffle);
    ui_show_toast(g_music_loop ? "已开启列表循环" : "已关闭自动循环", false);
}

/**
 * @brief  切换随机播放模式（供全屏歌词界面回调调用）
 */
static void on_music_toggle_shuffle(void)
{
    g_music_shuffle = !g_music_shuffle;
    view_lyrics_sync_controls(media_music_get_state(), g_music_loop, g_music_shuffle);
    ui_show_toast(g_music_shuffle ? "已开启随机播放" : "已切回顺序播放", false);
}

/* 全屏歌词回调适配桥接函数 */
static void bridge_lyrics_play_pause(void) { on_music_play_pause(NULL); }
static void bridge_lyrics_prev(void)       { on_music_prev(NULL); }
static void bridge_lyrics_next(void)       { on_music_next(NULL); }
static void bridge_lyrics_loop(void)       { on_music_loop(NULL); }

/**
 * @brief  刷新按钮点击回调，重新扫描本地音乐目录并重建歌曲列表
 * @param  e  LVGL 事件对象（未使用）
 */
static void on_music_rescan(lv_event_t *e)
{
    (void)e;
    g_music_cnt = media_scan_music(g_music_items, MEDIA_MAX_FILES);
    rebuild_music_list();
    ui_show_toast("已重新扫描 assets/music/ 目录", false);
}

/**
 * @brief  清空并按当前 g_music_items 与主题配色重新构建左侧本地音乐列表控件
 */
static void rebuild_music_list(void)
{
    if (!g_music_list) return;
    lv_obj_clean(g_music_list);

    if (g_music_hdr_lbl) {
        lv_label_set_text_fmt(g_music_hdr_lbl, "本地音乐 (%d)", g_music_cnt);
    }

    const ui_theme_preset_t *th = ui_theme_current();
    for (int i = 0; i < g_music_cnt; i++) {
        bool sel = (i == g_music_cur); /* sel: 当前条目是否为选中/播放曲目 */
        lv_obj_t *row = lv_obj_create(g_music_list);
        lv_obj_set_size(row, LV_PCT(100), 62);
        lv_obj_set_style_bg_color(row, lv_color_hex(sel ? th->soft_bg : UI_COLOR_WHITE), 0);
        lv_obj_set_style_border_color(row, lv_color_hex(sel ? th->primary : UI_COLOR_BORDER), 0);
        lv_obj_set_style_border_width(row, sel ? 2 : 1, 0);
        lv_obj_set_style_radius(row, 12, 0);
        lv_obj_set_style_pad_hor(row, 12, 0);
        lv_obj_set_flex_flow(row, LV_FLEX_FLOW_ROW);
        lv_obj_set_flex_align(row, LV_FLEX_ALIGN_SPACE_BETWEEN, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
        lv_obj_set_scrollable(row, false);
        lv_obj_set_clickable(row, true);
        lv_obj_add_event_cb(row, on_music_item_clicked, LV_EVENT_CLICKED, (void *)(intptr_t)i);

        lv_obj_t *left = lv_obj_create(row);
        lv_obj_set_flex_grow(left, 1);
        lv_obj_set_height(left, LV_SIZE_CONTENT);
        lv_obj_set_style_bg_opa(left, LV_OPA_TRANSP, 0);
        lv_obj_set_style_border_width(left, 0, 0);
        lv_obj_set_style_pad_all(left, 0, 0);
        lv_obj_set_flex_flow(left, LV_FLEX_FLOW_COLUMN);
        lv_obj_set_scrollable(left, false);
        lv_obj_set_clickable(left, false);

        lv_obj_t *t = lv_label_create(left);
        lv_label_set_text_fmt(t, "%s%s", sel ? LV_SYMBOL_PLAY "  " : "", g_music_items[i].name);
        lv_obj_set_style_text_font(t, font_zh_16(), 0);
        lv_obj_set_style_text_color(t, lv_color_hex(sel ? th->primary : UI_COLOR_INK), 0);

        lv_obj_t *s = lv_label_create(left);
        lv_label_set_text(s, g_music_items[i].filename);
        lv_obj_set_style_text_font(s, font_zh_14(), 0);
        lv_obj_set_style_text_color(s, lv_color_hex(UI_COLOR_MUTED), 0);

        char dur[16]; /* dur: 单曲时长格式化缓存 */
        fmt_mmss(g_music_items[i].duration_sec, dur, sizeof(dur));
        lv_obj_t *dl = lv_label_create(row);
        lv_label_set_text(dl, dur);
        lv_obj_set_style_text_font(dl, font_zh_14(), 0);
        lv_obj_set_style_text_color(dl, lv_color_hex(UI_COLOR_SUBTLE), 0);
    }
}

/**
 * @brief  创建圆形图标控制按钮（支持主题主色实心样式与浅底描边样式）
 * @param  parent   父容器 LVGL 对象
 * @param  sym      LVGL 内置符号字符串（如 LV_SYMBOL_PLAY）
 * @param  sz       按钮直径（像素）
 * @param  filled   true=主题主色实心样式，false=浅色描边样式
 * @param  cb       点击事件回调函数
 * @param  out_lbl  输出参数，回传内部符号标签句柄供后续切换图标，可为 NULL
 * @return 创建成功的按钮 LVGL 对象
 */
static lv_obj_t *make_icon_btn(lv_obj_t *parent, const char *sym, int sz, bool filled,
                               lv_event_cb_t cb, lv_obj_t **out_lbl)
{
    const ui_theme_preset_t *th = ui_theme_current();
    lv_obj_t *b = lv_button_create(parent);
    lv_obj_set_size(b, sz, sz);
    lv_obj_set_style_radius(b, LV_RADIUS_CIRCLE, 0);
    lv_obj_set_style_bg_color(b, lv_color_hex(filled ? th->primary : UI_COLOR_SURFACE), 0);
    lv_obj_set_style_bg_color(b, lv_color_hex(filled ? th->primary_press : UI_COLOR_BORDER), LV_STATE_PRESSED);
    lv_obj_set_style_bg_opa(b, LV_OPA_COVER, 0);
    lv_obj_set_style_border_color(b, lv_color_hex(UI_COLOR_BORDER), 0);
    lv_obj_set_style_border_width(b, filled ? 0 : 1, 0);
    lv_obj_set_style_shadow_width(b, 0, 0);
    lv_obj_add_event_cb(b, cb, LV_EVENT_CLICKED, NULL);
    lv_obj_t *l = lv_label_create(b);
    lv_label_set_text(l, sym);
    lv_obj_set_style_text_font(l, &lv_font_montserrat_16, 0);
    lv_obj_set_style_text_color(l, lv_color_hex(filled ? UI_COLOR_WHITE : UI_COLOR_INK), 0);
    lv_obj_center(l);
    if (out_lbl) *out_lbl = l;
    return b;
}

/**
 * @brief  创建本地音乐播放视图（左栏 310px 歌曲列表 + 右栏播放器主卡片）
 * @param  parent  父容器 LVGL 对象
 * @return 创建成功的音乐视图根容器对象
 */
lv_obj_t *view_music_create(lv_obj_t *parent)
{
    media_init();
    g_music_cnt = media_scan_music(g_music_items, MEDIA_MAX_FILES);
    const ui_theme_preset_t *th = ui_theme_current();

    lv_obj_t *root = lv_obj_create(parent);
    lv_obj_set_size(root, LV_PCT(100), LV_PCT(100));
    lv_obj_set_style_bg_color(root, lv_color_hex(UI_COLOR_BG), 0);
    lv_obj_set_style_border_width(root, 0, 0);
    lv_obj_set_style_pad_all(root, 0, 0);
    lv_obj_set_flex_flow(root, LV_FLEX_FLOW_ROW);
    lv_obj_set_scrollable(root, false);

    /* 左栏：歌曲列表侧边栏（310px 宽，右侧 2px 分割线） */
    lv_obj_t *left = lv_obj_create(root);
    lv_obj_set_size(left, 310, LV_PCT(100));
    lv_obj_set_style_bg_color(left, lv_color_hex(UI_COLOR_SIDEBAR), 0);
    lv_obj_set_style_border_color(left, lv_color_hex(UI_COLOR_BORDER), 0);
    lv_obj_set_style_border_width(left, 2, 0);
    lv_obj_set_style_border_side(left, LV_BORDER_SIDE_RIGHT, 0);
    lv_obj_set_style_radius(left, 0, 0);
    lv_obj_set_style_pad_all(left, 14, 0);
    lv_obj_set_style_pad_row(left, 12, 0);
    lv_obj_set_flex_flow(left, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_scrollable(left, false);

    lv_obj_t *lhdr = lv_obj_create(left);
    lv_obj_set_size(lhdr, LV_PCT(100), 36);
    lv_obj_set_style_bg_opa(lhdr, LV_OPA_TRANSP, 0);
    lv_obj_set_style_border_width(lhdr, 0, 0);
    lv_obj_set_style_pad_all(lhdr, 0, 0);
    lv_obj_set_flex_flow(lhdr, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(lhdr, LV_FLEX_ALIGN_SPACE_BETWEEN, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);

    g_music_hdr_lbl = lv_label_create(lhdr);
    lv_obj_set_style_text_font(g_music_hdr_lbl, font_zh_20(), 0);
    lv_obj_set_style_text_color(g_music_hdr_lbl, lv_color_hex(UI_COLOR_INK), 0);

    make_icon_btn(lhdr, LV_SYMBOL_REFRESH, 34, false, on_music_rescan, NULL);

    g_music_list = lv_obj_create(left);
    lv_obj_set_width(g_music_list, LV_PCT(100));
    lv_obj_set_flex_grow(g_music_list, 1);
    lv_obj_set_style_bg_opa(g_music_list, LV_OPA_TRANSP, 0);
    lv_obj_set_style_border_width(g_music_list, 0, 0);
    lv_obj_set_style_pad_all(g_music_list, 0, 0);
    lv_obj_set_style_pad_row(g_music_list, 8, 0);
    lv_obj_set_flex_flow(g_music_list, LV_FLEX_FLOW_COLUMN);

    /* 右栏：播放器主内容区与悬浮白卡 */
    lv_obj_t *right_bg = lv_obj_create(root);
    lv_obj_set_flex_grow(right_bg, 1);
    lv_obj_set_height(right_bg, LV_PCT(100));
    lv_obj_set_style_bg_color(right_bg, lv_color_hex(UI_COLOR_BG), 0);
    lv_obj_set_style_border_width(right_bg, 0, 0);
    lv_obj_set_style_pad_all(right_bg, 22, 0);
    lv_obj_set_scrollable(right_bg, false);

    lv_obj_t *right = lv_obj_create(right_bg);
    lv_obj_set_size(right, LV_PCT(100), LV_PCT(100));
    ui_style_elevated_card(right, 18);
    lv_obj_set_style_pad_all(right, 30, 0);
    lv_obj_set_style_pad_row(right, 22, 0);
    lv_obj_set_flex_flow(right, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_flex_align(right, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    lv_obj_set_scrollable(right, false);

    /* 上半区：方形音频封面与曲目元数据 */
    lv_obj_t *top_info = lv_obj_create(right);
    lv_obj_set_size(top_info, LV_PCT(100), 206);
    lv_obj_set_style_bg_opa(top_info, LV_OPA_TRANSP, 0);
    lv_obj_set_style_border_width(top_info, 0, 0);
    lv_obj_set_style_pad_all(top_info, 0, 0);
    lv_obj_set_flex_flow(top_info, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(top_info, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    lv_obj_set_style_pad_column(top_info, 26, 0);
    lv_obj_set_scrollable(top_info, false);

    g_music_cover = lv_obj_create(top_info);
    lv_obj_set_size(g_music_cover, 188, 188);
    lv_obj_set_style_bg_color(g_music_cover, lv_color_hex(th->primary), 0);
    lv_obj_set_style_radius(g_music_cover, 18, 0);
    lv_obj_set_style_border_width(g_music_cover, 0, 0);
    lv_obj_set_style_shadow_width(g_music_cover, 18, 0);
    lv_obj_set_style_shadow_ofs_y(g_music_cover, 6, 0);
    lv_obj_set_style_shadow_opa(g_music_cover, LV_OPA_20, 0);
    lv_obj_set_scrollable(g_music_cover, false);
    lv_obj_set_clickable(g_music_cover, true);
    lv_obj_add_event_cb(g_music_cover, open_fullscreen_lyrics, LV_EVENT_CLICKED, NULL);
    lv_obj_t *cl = lv_label_create(g_music_cover);
    lv_label_set_text(cl, LV_SYMBOL_AUDIO);
    lv_obj_set_style_text_font(cl, &lv_font_montserrat_28, 0);
    lv_obj_set_style_text_color(cl, lv_color_hex(UI_COLOR_WHITE), 0);
    lv_obj_center(cl);

    lv_obj_t *meta = lv_obj_create(top_info);
    lv_obj_set_flex_grow(meta, 1);
    lv_obj_set_height(meta, LV_SIZE_CONTENT);
    lv_obj_set_style_bg_opa(meta, LV_OPA_TRANSP, 0);
    lv_obj_set_style_border_width(meta, 0, 0);
    lv_obj_set_flex_flow(meta, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_style_pad_row(meta, 8, 0);

    g_music_title = lv_label_create(meta);
    lv_label_set_text(g_music_title, g_music_cnt > 0 ? g_music_items[0].name : "暂无音乐");
    lv_obj_set_style_text_font(g_music_title, font_zh_28(), 0);
    lv_obj_set_style_text_color(g_music_title, lv_color_hex(UI_COLOR_INK), 0);

    g_music_sub = lv_label_create(meta);
    lv_label_set_text(g_music_sub, "将 MP3 / WAV 放入 assets/music/ 即可播放");
    lv_obj_set_style_text_font(g_music_sub, font_zh_14(), 0);
    lv_obj_set_style_text_color(g_music_sub, lv_color_hex(UI_COLOR_MUTED), 0);

    g_music_lrc_line = lv_label_create(meta);
    lv_label_set_text(g_music_lrc_line, "点击封面或下方按钮进入沉浸全屏歌词");
    lv_obj_set_width(g_music_lrc_line, LV_PCT(100));
    lv_label_set_long_mode(g_music_lrc_line, LV_LABEL_LONG_SCROLL_CIRCULAR);
    lv_obj_set_style_text_font(g_music_lrc_line, font_zh_16(), 0);
    lv_obj_set_style_text_color(g_music_lrc_line, lv_color_hex(th->primary), 0);

    g_music_lrc_btn = lv_button_create(meta);
    lv_obj_set_size(g_music_lrc_btn, 148, 36);
    lv_obj_set_style_radius(g_music_lrc_btn, 18, 0);
    lv_obj_set_style_bg_color(g_music_lrc_btn, lv_color_hex(th->soft_bg), 0);
    lv_obj_set_style_border_color(g_music_lrc_btn, lv_color_hex(th->primary), 0);
    lv_obj_set_style_border_width(g_music_lrc_btn, 1, 0);
    lv_obj_set_style_shadow_width(g_music_lrc_btn, 0, 0);
    lv_obj_add_event_cb(g_music_lrc_btn, open_fullscreen_lyrics, LV_EVENT_CLICKED, NULL);
    lv_obj_t *lbtn_lbl = lv_label_create(g_music_lrc_btn);
    lv_label_set_text(lbtn_lbl, LV_SYMBOL_AUDIO "  全屏歌词");
    lv_obj_set_style_text_font(lbtn_lbl, font_zh_14(), 0);
    lv_obj_set_style_text_color(lbtn_lbl, lv_color_hex(th->primary), 0);
    lv_obj_center(lbtn_lbl);

    /* 中部区：播放进度条与当前/总时长显示 */
    lv_obj_t *prog_box = lv_obj_create(right);
    lv_obj_set_size(prog_box, LV_PCT(100), 48);
    lv_obj_set_style_bg_opa(prog_box, LV_OPA_TRANSP, 0);
    lv_obj_set_style_border_width(prog_box, 0, 0);
    lv_obj_set_style_pad_all(prog_box, 0, 0);
    lv_obj_set_flex_flow(prog_box, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_style_pad_row(prog_box, 8, 0);
    lv_obj_set_scrollable(prog_box, false);

    g_music_slider = lv_slider_create(prog_box);
    lv_obj_set_width(g_music_slider, LV_PCT(100));
    lv_obj_set_height(g_music_slider, 7);
    lv_obj_set_style_bg_color(g_music_slider, lv_color_hex(UI_COLOR_BORDER), LV_PART_MAIN);
    lv_obj_set_style_bg_color(g_music_slider, lv_color_hex(th->primary), LV_PART_INDICATOR);
    lv_obj_set_style_bg_color(g_music_slider, lv_color_hex(th->primary), LV_PART_KNOB);

    lv_obj_t *trow = lv_obj_create(prog_box);
    lv_obj_set_size(trow, LV_PCT(100), LV_SIZE_CONTENT);
    lv_obj_set_style_bg_opa(trow, LV_OPA_TRANSP, 0);
    lv_obj_set_style_border_width(trow, 0, 0);
    lv_obj_set_style_pad_all(trow, 0, 0);
    lv_obj_set_flex_flow(trow, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(trow, LV_FLEX_ALIGN_SPACE_BETWEEN, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);

    g_music_t_cur = lv_label_create(trow);
    lv_label_set_text(g_music_t_cur, "00:00");
    lv_obj_set_style_text_font(g_music_t_cur, font_zh_14(), 0);
    lv_obj_set_style_text_color(g_music_t_cur, lv_color_hex(UI_COLOR_MUTED), 0);

    g_music_t_tot = lv_label_create(trow);
    lv_label_set_text(g_music_t_tot, "00:10");
    lv_obj_set_style_text_font(g_music_t_tot, font_zh_14(), 0);
    lv_obj_set_style_text_color(g_music_t_tot, lv_color_hex(UI_COLOR_MUTED), 0);

    /* 下部区：循环/上一曲/播放暂停/下一曲/停止控制排 */
    lv_obj_t *ctrl = lv_obj_create(right);
    lv_obj_set_size(ctrl, LV_PCT(100), 68);
    lv_obj_set_style_bg_opa(ctrl, LV_OPA_TRANSP, 0);
    lv_obj_set_style_border_width(ctrl, 0, 0);
    lv_obj_set_flex_flow(ctrl, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(ctrl, LV_FLEX_ALIGN_SPACE_EVENLY, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    lv_obj_set_scrollable(ctrl, false);

    make_icon_btn(ctrl, LV_SYMBOL_LOOP, 44, false, on_music_loop, NULL);
    make_icon_btn(ctrl, LV_SYMBOL_PREV, 48, false, on_music_prev, NULL);
    g_music_play_btn = make_icon_btn(ctrl, LV_SYMBOL_PLAY, 62, true,  on_music_play_pause, &g_music_play_lbl);
    make_icon_btn(ctrl, LV_SYMBOL_NEXT, 48, false, on_music_next, NULL);
    make_icon_btn(ctrl, LV_SYMBOL_STOP, 44, false, on_music_stop, NULL);

    view_lyrics_callbacks_t lcbs = {
        .on_play_pause     = bridge_lyrics_play_pause,
        .on_prev           = bridge_lyrics_prev,
        .on_next           = bridge_lyrics_next,
        .on_toggle_loop    = bridge_lyrics_loop,
        .on_toggle_shuffle = on_music_toggle_shuffle
    };
    view_lyrics_init(&lcbs);
    if (g_music_cnt > 0) {
        view_lyrics_load_track(&g_music_items[0], 0);
        char tot[16];
        fmt_mmss(g_music_items[0].duration_sec, tot, sizeof(tot));
        lv_label_set_text(g_music_t_tot, tot);
    }
    view_lyrics_sync_controls(MEDIA_STATE_STOPPED, g_music_loop, g_music_shuffle);

    if (!g_media_theme_reg) {
        g_media_theme_reg = true;
        ui_theme_register_listener(apply_media_theme);
    }
    rebuild_music_list();
    return root;
}

/* =========================================================================
 * 视频全屏影院模式（约束：仅在全屏浮层激活时启动播放，退出全屏立即停止进程）
 * 1024x600 对称布局：顶栏 60px + 中央 1024x480 视频视口 + 底栏 60px，与 mplayer fbdev2 居中绘制零偏移对齐
 * ========================================================================= */

/**
 * @brief  根据视频播放器状态同步刷新全屏浮层的播放按钮图标、状态标签及视口中央提示
 * @param  st  当前视频播放状态（MEDIA_STATE_PLAYING / MEDIA_STATE_PAUSED / MEDIA_STATE_STOPPED）
 */
static void update_fs_status_ui(media_state_t st)
{
    if (g_fs_play_lbl) {
        lv_label_set_text(g_fs_play_lbl, st == MEDIA_STATE_PLAYING ? LV_SYMBOL_PAUSE : LV_SYMBOL_PLAY);
    }
    if (g_fs_state_lbl) {
        if (st == MEDIA_STATE_PLAYING) {
            lv_label_set_text(g_fs_state_lbl, "播放中");
            lv_obj_set_style_text_color(g_fs_state_lbl, lv_color_hex(0x4ADE80), 0);
        } else if (st == MEDIA_STATE_PAUSED) {
            lv_label_set_text(g_fs_state_lbl, "已暂停");
            lv_obj_set_style_text_color(g_fs_state_lbl, lv_color_hex(0xFACC15), 0);
        } else {
            lv_label_set_text(g_fs_state_lbl, "已停止");
            lv_obj_set_style_text_color(g_fs_state_lbl, lv_color_hex(0x94A3B8), 0);
        }
    }
    if (g_fs_vp_lbl) {
        lv_obj_set_hidden(g_fs_vp_lbl, st == MEDIA_STATE_PLAYING);
        if (st == MEDIA_STATE_PAUSED) {
            lv_label_set_text(g_fs_vp_lbl, "视频已暂停 · 点击下方播放键继续");
        } else if (st == MEDIA_STATE_STOPPED) {
            lv_label_set_text(g_fs_vp_lbl, "播放已停止 · 点击播放或右上角「选集」切换视频");
        }
    }
}

/**
 * @brief  进入 1024x600 全屏影院态并启动指定索引的本地视频播放（支持首尾回绕）
 * @param  idx  目标视频在 g_video_items 中的索引
 */
static void start_fullscreen_video(int idx)
{
    if (g_video_cnt <= 0) {
        ui_show_toast("assets/video/ 暂无视频文件（可放入 MP4/AVI）", true);
        return;
    }
    if (idx < 0) idx = g_video_cnt - 1;
    if (idx >= g_video_cnt) idx = 0;
    g_video_cur = idx;

    /* 步骤 1：进入全屏视频前先立即关闭可能打开的全屏歌词浮层，再显示全屏黑底浮层 */
    view_lyrics_hide_immediate();
    g_video_fullscreen = true;
    g_fs_paused_by_drawer = false;
    if (g_fs_drawer)  { ui_anim_cancel(g_fs_drawer); lv_obj_set_hidden(g_fs_drawer, true); }
    if (g_fs_overlay) lv_obj_set_hidden(g_fs_overlay, false);
    if (g_fs_title_lbl) lv_label_set_text(g_fs_title_lbl, g_video_items[idx].filename);
    if (g_video_stage_lb) lv_label_set_text_fmt(g_video_stage_lb, "当前选中：%s", g_video_items[idx].filename);
    if (g_fs_slider) lv_slider_set_value(g_fs_slider, 0, LV_ANIM_OFF);
    if (g_fs_time_lbl) lv_label_set_text(g_fs_time_lbl, "00:00");

    rebuild_video_list();
    rebuild_fs_drawer_list();

    /* 强制立即提交一帧 LVGL 全屏重绘至 framebuffer，避免 mplayer 启动抢画导致顶底栏缺失 */
    if (g_fs_overlay) lv_obj_invalidate(g_fs_overlay);
    lv_refr_now(NULL);

    /* 步骤 2：在 y=60..540（1024x480）居中区域启动视频解码输出，与上下 60px 控制栏无重叠 */
    if (media_video_play(g_video_items[idx].path, 0, 60, 1024, 480) == 0) {
        update_fs_status_ui(MEDIA_STATE_PLAYING);
    } else {
        update_fs_status_ui(MEDIA_STATE_STOPPED);
        ui_show_toast("启动视频播放器失败", true);
    }
}

/**
 * @brief  退出全屏影院态，立即终止后端视频播放进程并触发主屏幕整帧重绘
 */
static void exit_video_fullscreen(void)
{
    bool was_fs = g_video_fullscreen;
    /* 退出全屏时必须先停止视频子进程，防止 fbdev2 继续覆写常规 UI 画面 */
    if (media_video_get_state() != MEDIA_STATE_STOPPED) {
        media_video_stop();
    }
    if (!was_fs) {
        return;
    }
    g_video_fullscreen = false;
    g_fs_paused_by_drawer = false;
    if (g_fs_drawer)  { ui_anim_cancel(g_fs_drawer); lv_obj_set_hidden(g_fs_drawer, true); }
    if (g_fs_overlay) lv_obj_set_hidden(g_fs_overlay, true);
    update_fs_status_ui(MEDIA_STATE_STOPPED);
    if (lv_screen_active()) lv_obj_invalidate(lv_screen_active());
}

/**
 * @brief  普通页视频列表条目点击回调，直接全屏播放所选视频
 * @param  e  LVGL 事件对象，user_data 携带视频索引
 */
static void on_video_item_clicked(lv_event_t *e)
{
    start_fullscreen_video((int)(intptr_t)lv_event_get_user_data(e));
}

/**
 * @brief  预览卡片「进入全屏播放」按钮回调，播放当前选中视频
 * @param  e  LVGL 事件对象（未使用）
 */
static void on_video_enter_fs(lv_event_t *e)
{
    (void)e;
    start_fullscreen_video(g_video_cur);
}

/**
 * @brief  全屏顶栏「退出全屏」按钮点击回调
 * @param  e  LVGL 事件对象（未使用）
 */
static void on_fs_exit_clicked(lv_event_t *e)
{
    (void)e;
    exit_video_fullscreen();
}

/**
 * @brief  全屏底栏播放/暂停按钮回调，自动收起选集抽屉并切换视频播放状态
 * @param  e  LVGL 事件对象（未使用）
 */
static void on_fs_play_pause(lv_event_t *e)
{
    (void)e;
    if (!g_video_fullscreen) return;
    if (g_fs_drawer && !lv_obj_is_hidden(g_fs_drawer)) {
        lv_obj_set_hidden(g_fs_drawer, true);
        g_fs_paused_by_drawer = false;
    }
    media_state_t st = media_video_get_state();
    if (st == MEDIA_STATE_STOPPED) {
        start_fullscreen_video(g_video_cur);
    } else {
        media_video_toggle_pause();
        st = media_video_get_state();
        update_fs_status_ui(st);
        if (st == MEDIA_STATE_PAUSED && g_fs_viewport) {
            lv_obj_invalidate(g_fs_viewport);
        }
    }
}

/**
 * @brief  全屏底栏停止按钮点击回调，终止视频播放并复位进度与视口提示
 * @param  e  LVGL 事件对象（未使用）
 */
static void on_fs_stop_clicked(lv_event_t *e)
{
    (void)e;
    media_video_stop();
    g_fs_paused_by_drawer = false;
    if (g_fs_slider) lv_slider_set_value(g_fs_slider, 0, LV_ANIM_OFF);
    if (g_fs_time_lbl) lv_label_set_text(g_fs_time_lbl, "00:00");
    update_fs_status_ui(MEDIA_STATE_STOPPED);
    if (g_fs_viewport) lv_obj_invalidate(g_fs_viewport);
}

/**
 * @brief  全屏底栏「上一个视频」按钮回调
 * @param  e  LVGL 事件对象（未使用）
 */
static void on_fs_prev(lv_event_t *e) { (void)e; start_fullscreen_video(g_video_cur - 1); }

/**
 * @brief  全屏底栏「下一个视频」按钮回调
 * @param  e  LVGL 事件对象（未使用）
 */
static void on_fs_next(lv_event_t *e) { (void)e; start_fullscreen_video(g_video_cur + 1); }

/**
 * @brief  右侧选集抽屉滑出收起完成回调：刷新清掉残影后恢复被抽屉暂停的视频播放
 */
static void on_fs_drawer_closed(void)
{
    if (g_fs_viewport) lv_obj_invalidate(g_fs_viewport);
    if (g_fs_paused_by_drawer && g_video_fullscreen &&
        media_video_get_state() == MEDIA_STATE_PAUSED) {
        g_fs_paused_by_drawer = false;
        lv_refr_now(NULL);
        media_video_toggle_pause();
        update_fs_status_ui(MEDIA_STATE_PLAYING);
    }
}

/**
 * @brief  全屏顶栏「选集」按钮回调，切换右侧选集抽屉滑入/滑出并与视频暂停态联动防画面覆写
 * @param  e  LVGL 事件对象（未使用）
 */
static void on_fs_toggle_drawer(lv_event_t *e)
{
    (void)e;
    if (!g_fs_drawer) return;
    bool hidden = lv_obj_is_hidden(g_fs_drawer); /* hidden: 切换前抽屉是否处于隐藏态 */
    if (hidden) {
        /* 展开抽屉前先暂停视频，避免 mplayer 直接写 fbdev 覆盖抽屉界面 */
        if (media_video_get_state() == MEDIA_STATE_PLAYING) {
            media_video_toggle_pause();
            g_fs_paused_by_drawer = true;
            update_fs_status_ui(MEDIA_STATE_PAUSED);
        }
        g_video_cnt = media_scan_video(g_video_items, MEDIA_MAX_FILES);
        rebuild_fs_drawer_list();
        rebuild_video_list();
        ui_anim_slide_show(g_fs_drawer, 320, 0, 220);
    } else {
        ui_anim_slide_hide(g_fs_drawer, 320, 0, 180, on_fs_drawer_closed);
    }
}

/**
 * @brief  全屏选集抽屉内部条目点击回调，切换至对应索引视频播放
 * @param  e  LVGL 事件对象，user_data 携带视频下标
 */
static void on_fs_drawer_item_clicked(lv_event_t *e)
{
    int idx = (int)(intptr_t)lv_event_get_user_data(e);
    start_fullscreen_video(idx);
}

/**
 * @brief  清空并按当前 g_video_items 重新构建全屏选集抽屉内的视频列表
 */
static void rebuild_fs_drawer_list(void)
{
    if (!g_fs_drawer_list) return;
    lv_obj_clean(g_fs_drawer_list);
    const ui_theme_preset_t *th = ui_theme_current();

    if (g_video_cnt <= 0) {
        lv_obj_t *l = lv_label_create(g_fs_drawer_list);
        lv_label_set_text(l, "暂无本地视频");
        lv_obj_set_style_text_font(l, font_zh_14(), 0);
        lv_obj_set_style_text_color(l, lv_color_hex(0x94A3B8), 0);
        return;
    }

    for (int i = 0; i < g_video_cnt; i++) {
        bool sel = (i == g_video_cur); /* sel: 当前条目是否为正在播放项 */
        lv_obj_t *row = lv_obj_create(g_fs_drawer_list);
        lv_obj_set_size(row, LV_PCT(100), 54);
        lv_obj_set_style_bg_color(row, lv_color_hex(sel ? th->primary : 0x1E293B), 0);
        lv_obj_set_style_border_color(row, lv_color_hex(sel ? th->primary : 0x334155), 0);
        lv_obj_set_style_border_width(row, 1, 0);
        lv_obj_set_style_radius(row, 10, 0);
        lv_obj_set_style_pad_hor(row, 12, 0);
        lv_obj_set_flex_flow(row, LV_FLEX_FLOW_ROW);
        lv_obj_set_flex_align(row, LV_FLEX_ALIGN_SPACE_BETWEEN, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
        lv_obj_set_scrollable(row, false);
        lv_obj_set_clickable(row, true);
        lv_obj_add_event_cb(row, on_fs_drawer_item_clicked, LV_EVENT_CLICKED, (void *)(intptr_t)i);

        lv_obj_t *nl = lv_label_create(row);
        lv_label_set_text_fmt(nl, "%s  %s", sel ? LV_SYMBOL_PLAY : LV_SYMBOL_VIDEO, g_video_items[i].name);
        lv_obj_set_style_text_font(nl, font_zh_14(), 0);
        lv_obj_set_style_text_color(nl, lv_color_hex(UI_COLOR_WHITE), 0);
        lv_obj_set_clickable(nl, false);
    }
}

/**
 * @brief  构建挂载于 lv_layer_top() 的 1024x600 全屏影院浮层（含顶栏、视口、底栏与右侧选集抽屉）
 */
static void build_fullscreen_video_overlay(void)
{
    if (g_fs_overlay) return;
    const ui_theme_preset_t *th = ui_theme_current();

    g_fs_overlay = lv_obj_create(lv_layer_top());
    lv_obj_set_size(g_fs_overlay, 1024, 600);
    lv_obj_set_pos(g_fs_overlay, 0, 0);
    lv_obj_set_style_bg_color(g_fs_overlay, lv_color_hex(0x000000), 0);
    lv_obj_set_style_border_width(g_fs_overlay, 0, 0);
    lv_obj_set_style_radius(g_fs_overlay, 0, 0);
    lv_obj_set_style_pad_all(g_fs_overlay, 0, 0);
    lv_obj_set_scrollable(g_fs_overlay, false);
    lv_obj_set_hidden(g_fs_overlay, true);

    /* 1. 顶部栏：固定占用 y=0..60（60px 高） */
    lv_obj_t *topbar = lv_obj_create(g_fs_overlay);
    lv_obj_set_size(topbar, 1024, 60);
    lv_obj_set_pos(topbar, 0, 0);
    lv_obj_set_style_bg_color(topbar, lv_color_hex(0x0F172A), 0);
    lv_obj_set_style_border_color(topbar, lv_color_hex(0x334155), 0);
    lv_obj_set_style_border_width(topbar, 1, 0);
    lv_obj_set_style_border_side(topbar, LV_BORDER_SIDE_BOTTOM, 0);
    lv_obj_set_style_radius(topbar, 0, 0);
    lv_obj_set_style_pad_hor(topbar, 16, 0);
    lv_obj_set_flex_flow(topbar, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(topbar, LV_FLEX_ALIGN_SPACE_BETWEEN, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    lv_obj_set_scrollable(topbar, false);

    lv_obj_t *btn_back = lv_button_create(topbar);
    lv_obj_set_size(btn_back, 116, 38);
    lv_obj_set_style_bg_color(btn_back, lv_color_hex(0x1E293B), 0);
    lv_obj_set_style_border_color(btn_back, lv_color_hex(0x475569), 0);
    lv_obj_set_style_border_width(btn_back, 1, 0);
    lv_obj_set_style_radius(btn_back, 10, 0);
    lv_obj_set_style_shadow_width(btn_back, 0, 0);
    lv_obj_add_event_cb(btn_back, on_fs_exit_clicked, LV_EVENT_CLICKED, NULL);
    lv_obj_t *bl = lv_label_create(btn_back);
    lv_label_set_text(bl, LV_SYMBOL_LEFT " 退出全屏");
    lv_obj_set_style_text_font(bl, font_zh_14(), 0);
    lv_obj_set_style_text_color(bl, lv_color_hex(UI_COLOR_WHITE), 0);
    lv_obj_center(bl);

    lv_obj_t *mid_info = lv_obj_create(topbar);
    lv_obj_set_size(mid_info, LV_SIZE_CONTENT, LV_SIZE_CONTENT);
    lv_obj_set_style_bg_opa(mid_info, LV_OPA_TRANSP, 0);
    lv_obj_set_style_border_width(mid_info, 0, 0);
    lv_obj_set_style_pad_all(mid_info, 0, 0);
    lv_obj_set_flex_flow(mid_info, LV_FLEX_FLOW_ROW);
    lv_obj_set_style_pad_column(mid_info, 12, 0);

    g_fs_title_lbl = lv_label_create(mid_info);
    lv_label_set_text(g_fs_title_lbl, "全屏影院");
    lv_obj_set_style_text_font(g_fs_title_lbl, font_zh_16(), 0);
    lv_obj_set_style_text_color(g_fs_title_lbl, lv_color_hex(UI_COLOR_WHITE), 0);

    g_fs_state_lbl = lv_label_create(mid_info);
    lv_label_set_text(g_fs_state_lbl, "已停止");
    lv_obj_set_style_text_font(g_fs_state_lbl, font_zh_14(), 0);
    lv_obj_set_style_text_color(g_fs_state_lbl, lv_color_hex(0x94A3B8), 0);

    lv_obj_t *btn_list = lv_button_create(topbar);
    lv_obj_set_size(btn_list, 108, 38);
    lv_obj_set_style_bg_color(btn_list, lv_color_hex(0x1E293B), 0);
    lv_obj_set_style_border_color(btn_list, lv_color_hex(0x475569), 0);
    lv_obj_set_style_border_width(btn_list, 1, 0);
    lv_obj_set_style_radius(btn_list, 10, 0);
    lv_obj_set_style_shadow_width(btn_list, 0, 0);
    lv_obj_add_event_cb(btn_list, on_fs_toggle_drawer, LV_EVENT_CLICKED, NULL);
    lv_obj_t *ll = lv_label_create(btn_list);
    lv_label_set_text(ll, LV_SYMBOL_LIST " 选集");
    lv_obj_set_style_text_font(ll, font_zh_14(), 0);
    lv_obj_set_style_text_color(ll, lv_color_hex(UI_COLOR_WHITE), 0);
    lv_obj_center(ll);

    /* 2. 中央视频视口：固定占用 y=60..540（1024x480），与 mplayer fbdev2 居中输出区域精确匹配 */
    g_fs_viewport = lv_obj_create(g_fs_overlay);
    lv_obj_set_size(g_fs_viewport, 1024, 480);
    lv_obj_set_pos(g_fs_viewport, 0, 60);
    lv_obj_set_style_bg_color(g_fs_viewport, lv_color_hex(0x000000), 0);
    lv_obj_set_style_border_width(g_fs_viewport, 0, 0);
    lv_obj_set_style_radius(g_fs_viewport, 0, 0);
    lv_obj_set_style_pad_all(g_fs_viewport, 0, 0);
    lv_obj_set_scrollable(g_fs_viewport, false);

    g_fs_vp_lbl = lv_label_create(g_fs_viewport);
    lv_label_set_text(g_fs_vp_lbl, "准备全屏播放...");
    lv_obj_set_style_text_font(g_fs_vp_lbl, font_zh_20(), 0);
    lv_obj_set_style_text_color(g_fs_vp_lbl, lv_color_hex(0xCBD5E1), 0);
    lv_obj_center(g_fs_vp_lbl);

    /* 3. 底部控制栏：固定占用 y=540..600（60px 高） */
    lv_obj_t *bot = lv_obj_create(g_fs_overlay);
    lv_obj_set_size(bot, 1024, 60);
    lv_obj_set_pos(bot, 0, 540);
    lv_obj_set_style_bg_color(bot, lv_color_hex(0x0F172A), 0);
    lv_obj_set_style_border_color(bot, lv_color_hex(0x334155), 0);
    lv_obj_set_style_border_width(bot, 1, 0);
    lv_obj_set_style_border_side(bot, LV_BORDER_SIDE_TOP, 0);
    lv_obj_set_style_radius(bot, 0, 0);
    lv_obj_set_style_pad_hor(bot, 18, 0);
    lv_obj_set_flex_flow(bot, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(bot, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    lv_obj_set_style_pad_column(bot, 12, 0);
    lv_obj_set_scrollable(bot, false);

    lv_obj_t *bprev = lv_button_create(bot);
    lv_obj_set_size(bprev, 40, 40);
    lv_obj_set_style_radius(bprev, LV_RADIUS_CIRCLE, 0);
    lv_obj_set_style_bg_color(bprev, lv_color_hex(0x1E293B), 0);
    lv_obj_set_style_shadow_width(bprev, 0, 0);
    lv_obj_add_event_cb(bprev, on_fs_prev, LV_EVENT_CLICKED, NULL);
    lv_obj_t *lprev = lv_label_create(bprev);
    lv_label_set_text(lprev, LV_SYMBOL_PREV);
    lv_obj_set_style_text_color(lprev, lv_color_hex(UI_COLOR_WHITE), 0);
    lv_obj_center(lprev);

    g_fs_play_btn = lv_button_create(bot);
    lv_obj_set_size(g_fs_play_btn, 46, 46);
    lv_obj_set_style_radius(g_fs_play_btn, LV_RADIUS_CIRCLE, 0);
    lv_obj_set_style_bg_color(g_fs_play_btn, lv_color_hex(th->primary), 0);
    lv_obj_set_style_bg_color(g_fs_play_btn, lv_color_hex(th->primary_press), LV_STATE_PRESSED);
    lv_obj_set_style_shadow_width(g_fs_play_btn, 0, 0);
    lv_obj_add_event_cb(g_fs_play_btn, on_fs_play_pause, LV_EVENT_CLICKED, NULL);
    g_fs_play_lbl = lv_label_create(g_fs_play_btn);
    lv_label_set_text(g_fs_play_lbl, LV_SYMBOL_PLAY);
    lv_obj_set_style_text_color(g_fs_play_lbl, lv_color_hex(UI_COLOR_WHITE), 0);
    lv_obj_center(g_fs_play_lbl);

    lv_obj_t *bstop = lv_button_create(bot);
    lv_obj_set_size(bstop, 40, 40);
    lv_obj_set_style_radius(bstop, LV_RADIUS_CIRCLE, 0);
    lv_obj_set_style_bg_color(bstop, lv_color_hex(0x1E293B), 0);
    lv_obj_set_style_shadow_width(bstop, 0, 0);
    lv_obj_add_event_cb(bstop, on_fs_stop_clicked, LV_EVENT_CLICKED, NULL);
    lv_obj_t *lstop = lv_label_create(bstop);
    lv_label_set_text(lstop, LV_SYMBOL_STOP);
    lv_obj_set_style_text_color(lstop, lv_color_hex(UI_COLOR_WHITE), 0);
    lv_obj_center(lstop);

    lv_obj_t *bnext = lv_button_create(bot);
    lv_obj_set_size(bnext, 40, 40);
    lv_obj_set_style_radius(bnext, LV_RADIUS_CIRCLE, 0);
    lv_obj_set_style_bg_color(bnext, lv_color_hex(0x1E293B), 0);
    lv_obj_set_style_shadow_width(bnext, 0, 0);
    lv_obj_add_event_cb(bnext, on_fs_next, LV_EVENT_CLICKED, NULL);
    lv_obj_t *lnext = lv_label_create(bnext);
    lv_label_set_text(lnext, LV_SYMBOL_NEXT);
    lv_obj_set_style_text_color(lnext, lv_color_hex(UI_COLOR_WHITE), 0);
    lv_obj_center(lnext);

    g_fs_time_lbl = lv_label_create(bot);
    lv_label_set_text(g_fs_time_lbl, "00:00");
    lv_obj_set_style_text_font(g_fs_time_lbl, font_zh_14(), 0);
    lv_obj_set_style_text_color(g_fs_time_lbl, lv_color_hex(UI_COLOR_WHITE), 0);

    g_fs_slider = lv_slider_create(bot);
    lv_obj_set_flex_grow(g_fs_slider, 1);
    lv_obj_set_height(g_fs_slider, 6);
    lv_slider_set_range(g_fs_slider, 0, 100);
    lv_obj_set_style_bg_color(g_fs_slider, lv_color_hex(0x475569), LV_PART_MAIN);
    lv_obj_set_style_bg_color(g_fs_slider, lv_color_hex(th->primary), LV_PART_INDICATOR);
    lv_obj_set_style_bg_color(g_fs_slider, lv_color_hex(th->primary), LV_PART_KNOB);

    /* 4. 右侧全屏选集抽屉（320x480，展开前自动暂停视频防止画面覆盖） */
    g_fs_drawer = lv_obj_create(g_fs_overlay);
    lv_obj_set_size(g_fs_drawer, 320, 480);
    lv_obj_set_pos(g_fs_drawer, 704, 60);
    lv_obj_set_style_bg_color(g_fs_drawer, lv_color_hex(0x0F172A), 0);
    lv_obj_set_style_bg_opa(g_fs_drawer, LV_OPA_90, 0);
    lv_obj_set_style_border_color(g_fs_drawer, lv_color_hex(0x334155), 0);
    lv_obj_set_style_border_width(g_fs_drawer, 2, 0);
    lv_obj_set_style_border_side(g_fs_drawer, LV_BORDER_SIDE_LEFT, 0);
    lv_obj_set_style_radius(g_fs_drawer, 0, 0);
    lv_obj_set_style_pad_all(g_fs_drawer, 14, 0);
    lv_obj_set_style_pad_row(g_fs_drawer, 10, 0);
    lv_obj_set_flex_flow(g_fs_drawer, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_scrollable(g_fs_drawer, false);
    lv_obj_set_hidden(g_fs_drawer, true);

    lv_obj_t *dhdr = lv_label_create(g_fs_drawer);
    lv_label_set_text(dhdr, "全屏选集列表");
    lv_obj_set_style_text_font(dhdr, font_zh_16(), 0);
    lv_obj_set_style_text_color(dhdr, lv_color_hex(UI_COLOR_WHITE), 0);

    g_fs_drawer_list = lv_obj_create(g_fs_drawer);
    lv_obj_set_width(g_fs_drawer_list, LV_PCT(100));
    lv_obj_set_flex_grow(g_fs_drawer_list, 1);
    lv_obj_set_style_bg_opa(g_fs_drawer_list, LV_OPA_TRANSP, 0);
    lv_obj_set_style_border_width(g_fs_drawer_list, 0, 0);
    lv_obj_set_style_pad_all(g_fs_drawer_list, 0, 0);
    lv_obj_set_style_pad_row(g_fs_drawer_list, 8, 0);
    lv_obj_set_flex_flow(g_fs_drawer_list, LV_FLEX_FLOW_COLUMN);
}

/**
 * @brief  清空并按当前 g_video_items 与主题配色重新构建右侧本地视频列表控件
 */
static void rebuild_video_list(void)
{
    if (!g_video_list) return;
    lv_obj_clean(g_video_list);
    if (g_video_hdr_lbl) {
        lv_label_set_text_fmt(g_video_hdr_lbl, "本地视频 (%d)", g_video_cnt);
    }

    const ui_theme_preset_t *th = ui_theme_current();
    for (int i = 0; i < g_video_cnt; i++) {
        bool sel = (i == g_video_cur); /* sel: 当前条目是否为当前选中视频 */
        lv_obj_t *row = lv_obj_create(g_video_list);
        lv_obj_set_size(row, LV_PCT(100), 68);
        lv_obj_set_style_bg_color(row, lv_color_hex(sel ? th->soft_bg : UI_COLOR_WHITE), 0);
        lv_obj_set_style_border_color(row, lv_color_hex(sel ? th->primary : UI_COLOR_BORDER), 0);
        lv_obj_set_style_border_width(row, sel ? 2 : 1, 0);
        lv_obj_set_style_radius(row, 12, 0);
        lv_obj_set_style_pad_hor(row, 10, 0);
        lv_obj_set_flex_flow(row, LV_FLEX_FLOW_ROW);
        lv_obj_set_flex_align(row, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
        lv_obj_set_style_pad_column(row, 10, 0);
        lv_obj_set_scrollable(row, false);
        lv_obj_set_clickable(row, true);
        lv_obj_add_event_cb(row, on_video_item_clicked, LV_EVENT_CLICKED, (void *)(intptr_t)i);

        lv_obj_t *thumb = lv_obj_create(row);
        lv_obj_set_size(thumb, 52, 42);
        lv_obj_set_style_bg_color(thumb, lv_color_hex(sel ? th->primary : UI_COLOR_INK), 0);
        lv_obj_set_style_radius(thumb, 8, 0);
        lv_obj_set_style_border_width(thumb, 0, 0);
        lv_obj_set_scrollable(thumb, false);
        lv_obj_set_clickable(thumb, false);
        lv_obj_t *tl = lv_label_create(thumb);
        lv_label_set_text(tl, LV_SYMBOL_VIDEO);
        lv_obj_set_style_text_font(tl, &lv_font_montserrat_16, 0);
        lv_obj_set_style_text_color(tl, lv_color_hex(UI_COLOR_WHITE), 0);
        lv_obj_center(tl);

        lv_obj_t *info = lv_obj_create(row);
        lv_obj_set_flex_grow(info, 1);
        lv_obj_set_height(info, LV_SIZE_CONTENT);
        lv_obj_set_style_bg_opa(info, LV_OPA_TRANSP, 0);
        lv_obj_set_style_border_width(info, 0, 0);
        lv_obj_set_style_pad_all(info, 0, 0);
        lv_obj_set_flex_flow(info, LV_FLEX_FLOW_COLUMN);
        lv_obj_set_scrollable(info, false);
        lv_obj_set_clickable(info, false);

        lv_obj_t *nl = lv_label_create(info);
        lv_label_set_text(nl, g_video_items[i].filename);
        lv_obj_set_style_text_font(nl, font_zh_14(), 0);
        lv_obj_set_style_text_color(nl, lv_color_hex(UI_COLOR_INK), 0);

        lv_obj_t *sl = lv_label_create(info);
        lv_label_set_text(sl, sel ? "点击全屏播放" : "点击全屏播放");
        lv_obj_set_style_text_font(sl, font_zh_14(), 0);
        lv_obj_set_style_text_color(sl, lv_color_hex(UI_COLOR_MUTED), 0);
    }
}

/**
 * @brief  创建本地视频入口页（左侧全屏影院引导卡 + 右侧 286px 视频列表）并初始化全屏浮层
 * @param  parent  父容器 LVGL 对象
 * @return 创建成功的视频视图根容器对象
 */
lv_obj_t *view_video_create(lv_obj_t *parent)
{
    g_video_cnt = media_scan_video(g_video_items, MEDIA_MAX_FILES);
    const ui_theme_preset_t *th = ui_theme_current();

    lv_obj_t *root = lv_obj_create(parent);
    lv_obj_set_size(root, LV_PCT(100), LV_PCT(100));
    lv_obj_set_style_bg_color(root, lv_color_hex(UI_COLOR_BG), 0);
    lv_obj_set_style_border_width(root, 0, 0);
    lv_obj_set_style_pad_all(root, 18, 0);
    lv_obj_set_flex_flow(root, LV_FLEX_FLOW_ROW);
    lv_obj_set_style_pad_column(root, 16, 0);
    lv_obj_set_scrollable(root, false);

    /* 左侧：全屏影院入口预览卡（非全屏态不播放，点击按钮后进入 1024x600 全屏播放） */
    g_video_stage = lv_obj_create(root);
    lv_obj_set_flex_grow(g_video_stage, 1);
    lv_obj_set_height(g_video_stage, LV_PCT(100));
    lv_obj_set_style_bg_color(g_video_stage, lv_color_hex(0x0F172A), 0);
    lv_obj_set_style_radius(g_video_stage, 16, 0);
    lv_obj_set_style_border_color(g_video_stage, lv_color_hex(0x334155), 0);
    lv_obj_set_style_border_width(g_video_stage, 2, 0);
    lv_obj_set_style_pad_all(g_video_stage, 28, 0);
    lv_obj_set_style_pad_row(g_video_stage, 18, 0);
    lv_obj_set_flex_flow(g_video_stage, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_flex_align(g_video_stage, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    lv_obj_set_scrollable(g_video_stage, false);

    lv_obj_t *vico = lv_label_create(g_video_stage);
    lv_label_set_text(vico, LV_SYMBOL_VIDEO);
    lv_obj_set_style_text_font(vico, &lv_font_montserrat_28, 0);
    lv_obj_set_style_text_color(vico, lv_color_hex(0x94A3B8), 0);

    g_video_stage_lb = lv_label_create(g_video_stage);
    if (g_video_cnt > 0) {
        lv_label_set_text_fmt(g_video_stage_lb, "当前选中：%s", g_video_items[0].filename);
    } else {
        lv_label_set_text(g_video_stage_lb, "暂无本地视频（可放入 assets/video/）");
    }
    lv_obj_set_style_text_font(g_video_stage_lb, font_zh_20(), 0);
    lv_obj_set_style_text_color(g_video_stage_lb, lv_color_hex(UI_COLOR_WHITE), 0);

    lv_obj_t *vhint = lv_label_create(g_video_stage);
    lv_label_set_text(vhint, "自动切换全屏影院模式播放 · 退出全屏自动停止");
    lv_obj_set_style_text_font(vhint, font_zh_14(), 0);
    lv_obj_set_style_text_color(vhint, lv_color_hex(0x94A3B8), 0);

    g_video_enter_btn = lv_button_create(g_video_stage);
    lv_obj_set_size(g_video_enter_btn, 210, 48);
    lv_obj_set_style_bg_color(g_video_enter_btn, lv_color_hex(th->primary), 0);
    lv_obj_set_style_bg_color(g_video_enter_btn, lv_color_hex(th->primary_press), LV_STATE_PRESSED);
    lv_obj_set_style_radius(g_video_enter_btn, 12, 0);
    lv_obj_set_style_shadow_width(g_video_enter_btn, 0, 0);
    lv_obj_add_event_cb(g_video_enter_btn, on_video_enter_fs, LV_EVENT_CLICKED, NULL);
    lv_obj_t *ebl = lv_label_create(g_video_enter_btn);
    lv_label_set_text(ebl, LV_SYMBOL_PLAY "  进入全屏播放");
    lv_obj_set_style_text_font(ebl, font_zh_16(), 0);
    lv_obj_set_style_text_color(ebl, lv_color_hex(UI_COLOR_WHITE), 0);
    lv_obj_center(ebl);

    /* 右侧：本地视频列表侧栏（286px 宽） */
    lv_obj_t *right = lv_obj_create(root);
    lv_obj_set_size(right, 286, LV_PCT(100));
    ui_style_elevated_card(right, 16);
    lv_obj_set_style_bg_color(right, lv_color_hex(UI_COLOR_SIDEBAR), 0);
    lv_obj_set_style_pad_all(right, 14, 0);
    lv_obj_set_style_pad_row(right, 10, 0);
    lv_obj_set_flex_flow(right, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_scrollable(right, false);

    g_video_hdr_lbl = lv_label_create(right);
    lv_obj_set_style_text_font(g_video_hdr_lbl, font_zh_16(), 0);
    lv_obj_set_style_text_color(g_video_hdr_lbl, lv_color_hex(UI_COLOR_INK), 0);

    g_video_list = lv_obj_create(right);
    lv_obj_set_width(g_video_list, LV_PCT(100));
    lv_obj_set_flex_grow(g_video_list, 1);
    lv_obj_set_style_bg_opa(g_video_list, LV_OPA_TRANSP, 0);
    lv_obj_set_style_border_width(g_video_list, 0, 0);
    lv_obj_set_style_pad_all(g_video_list, 0, 0);
    lv_obj_set_style_pad_row(g_video_list, 8, 0);
    lv_obj_set_flex_flow(g_video_list, LV_FLEX_FLOW_COLUMN);

    build_fullscreen_video_overlay();

    if (!g_media_theme_reg) {
        g_media_theme_reg = true;
        ui_theme_register_listener(apply_media_theme);
    }
    rebuild_video_list();
    rebuild_fs_drawer_list();
    return root;
}

/**
 * @brief  周期性轮询音视频播放状态，更新进度条、已播时间，并处理音乐播完切歌与非全屏兜底停播
 */
void view_media_tick(void)
{
    /* 更新本地音乐播放进度与自动切歌 */
    static media_state_t prev_mst = MEDIA_STATE_STOPPED; /* prev_mst: 上一轮轮询记录的音乐播放状态，用于检测播完边沿 */
    media_state_t mst = media_music_get_state();         /* mst: 当前音乐播放器实时状态 */
    if (mst == MEDIA_STATE_PLAYING && g_music_cnt > 0) {
        int sec = media_music_get_elapsed_sec();         /* sec: 当前曲目已播放秒数 */
        int dur = g_music_items[g_music_cur].duration_sec;/* dur: 当前曲目总时长（秒） */
        if (dur > 0 && sec > dur) sec = dur;
        lv_slider_set_value(g_music_slider, sec, LV_ANIM_OFF);
        char cur[16];                                    /* cur: 已播放时长格式化缓存 */
        fmt_mmss(sec, cur, sizeof(cur));
        lv_label_set_text(g_music_t_cur, cur);
        if (g_music_lrc_line) {
            const char *ln = view_lyrics_get_current_line();
            if (ln && ln[0]) {
                lv_label_set_text(g_music_lrc_line, ln);
            } else if (view_lyrics_has_lrc()) {
                lv_label_set_text(g_music_lrc_line, "··· 前奏中 · 点击封面查看全屏歌词 ···");
            }
        }
    } else if (prev_mst == MEDIA_STATE_PLAYING && mst == MEDIA_STATE_STOPPED) {
        if (g_music_loop && g_music_cnt > 0) {
            play_music_index(pick_next_music_index());
        } else {
            lv_label_set_text(g_music_play_lbl, LV_SYMBOL_PLAY);
            view_lyrics_sync_controls(MEDIA_STATE_STOPPED, g_music_loop, g_music_shuffle);
        }
    }
    prev_mst = mst;

    /* 更新全屏视频进度，并在非全屏态兜底强停视频进程防止残留写屏 */
    static media_state_t prev_vst = MEDIA_STATE_STOPPED; /* prev_vst: 上一轮轮询记录的视频播放状态 */
    media_state_t vst = media_video_get_state();         /* vst: 当前视频播放器实时状态 */
    if (!g_video_fullscreen && vst != MEDIA_STATE_STOPPED) {
        media_video_stop();
        vst = MEDIA_STATE_STOPPED;
    }
    if (g_video_fullscreen && vst == MEDIA_STATE_PLAYING) {
        int sec = media_video_get_elapsed_sec();         /* sec: 当前视频已播放秒数 */
        char cur[16];                                    /* cur: 已播放时长格式化缓存 */
        fmt_mmss(sec, cur, sizeof(cur));
        if (g_fs_time_lbl) lv_label_set_text(g_fs_time_lbl, cur);
        if (g_fs_slider)   lv_slider_set_value(g_fs_slider, (sec * 10) % 100, LV_ANIM_OFF);
    } else if (vst == MEDIA_STATE_STOPPED && prev_vst == MEDIA_STATE_PLAYING) {
        update_fs_status_ui(MEDIA_STATE_STOPPED);
        if (g_fs_viewport) lv_obj_invalidate(g_fs_viewport);
    }
    prev_vst = vst;
}

/**
 * @brief  离开视频页面时的资源清理回调，立即退出全屏影院并停止视频进程
 */
void view_video_on_leave(void)
{
    exit_video_fullscreen();
}

void view_music_hide_lyrics(void)
{
    view_lyrics_hide_immediate();
}
