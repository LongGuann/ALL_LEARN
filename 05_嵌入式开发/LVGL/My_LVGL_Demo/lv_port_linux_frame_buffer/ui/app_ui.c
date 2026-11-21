#include "app_ui.h"
#include "lvgl/lvgl.h"
#include "lvgl/src/misc/lv_style.h"
#include <stdio.h>

void app_ui_init(void)
{
    // 活动屏幕
    lv_obj_t * screen = lv_scr_act();
    lv_obj_set_style_bg_color(screen, lv_color_hex(0x1B2430),0);

    /*A column container keeps the widgets stacked atfwefeswdfnd centred.*/
    // 创建控件, parent决定挂载位置
    // parent是指父对象 可以是屏幕, 容器, 另一个控件
    lv_obj_t * panel = lv_obj_create(screen);

    lv_obj_t * label = lv_label_create(panel);

    lv_obj_set_size(panel, 1024, 600);
    
    lv_obj_set_size(label, 460, 320);


    lv_label_set_text(label, "Hello LVGL");
    lv_obj_set_style_text_color(label, lv_color_hex(0x00ff00), 0);

    lv_obj_t *button = lv_btn_create(panel);
    lv_obj_t *label2 = lv_label_create(button);

    lv_obj_set_style_bg_color(button, lv_color_hex(0x00ff00), 0);
    
    lv_label_set_text(label2, "Click me");
    lv_obj_set_style_text_color(label2, lv_color_hex(0xFF0000), 0);
    lv_obj_center(label);
    lv_obj_center(button); 
}

static unsigned click_count;

static void boxs_clicked(lv_event_t *event)
{
    lv_obj_t *label = lv_event_get_user_data(event);
    lv_label_set_text_fmt(label, "Clicks: %u", ++click_count);
    printf("click_boxs :%d\n", click_count);
    fflush(stdout);
}

static int number[3];

static void boxs_clicked_color(lv_event_t *event) {
    
}

void Test_init(void) {
    lv_obj_t *screen = lv_scr_act();
    lv_obj_set_style_bg_color(screen, lv_color_hex(0x1B2430),0);

    lv_obj_t *panel = lv_obj_create(screen);
    lv_obj_set_size(panel, 1024,600);

    lv_obj_set_style_bg_color(panel, lv_color_hex(0xff0000), 0);



    lv_obj_t *boxs = lv_obj_create(panel);
    lv_obj_center(boxs);
    lv_obj_set_size(boxs, 150, 150);
    lv_obj_set_style_bg_color(boxs, lv_color_hex(0x0000ff), 0);

    lv_obj_t *boxs1 = lv_obj_create(panel);
    lv_obj_set_size(boxs1, 150, 150);
    lv_obj_set_style_bg_color(boxs1, lv_color_hex(0x0000ff), 0);
    lv_obj_align(boxs1, LV_ALIGN_CENTER, 0, -180);

    lv_obj_t *boxs2 = lv_obj_create(panel);
    lv_obj_set_size(boxs2, 150, 150);
    lv_obj_set_style_bg_color(boxs2, lv_color_hex(0x0000ff), 0);
    lv_obj_align(boxs2, LV_ALIGN_CENTER, 0, 180);

    lv_obj_t *boxs3 = lv_obj_create(panel);
    lv_obj_set_size(boxs3, 150, 150);
    lv_obj_set_style_bg_color(boxs3, lv_color_hex(0x0000ff), 0);
    lv_obj_align(boxs3, LV_ALIGN_CENTER, -180, 0);

    lv_obj_t *boxs4 = lv_obj_create(panel);
    lv_obj_set_size(boxs4, 150, 150);
    lv_obj_set_style_bg_color(boxs4, lv_color_hex(0x0000ff), 0);
    lv_obj_align(boxs4, LV_ALIGN_CENTER, 180, 0);

    lv_obj_t *counter = lv_label_create(boxs);
    lv_label_set_text(counter, "Clicks: 0");
    lv_obj_set_style_text_color(counter, lv_color_hex(0x00ff00), 0);
    lv_obj_align(counter, LV_ALIGN_CENTER, 0, -45);

    lv_obj_add_event_cb(boxs, boxs_clicked, LV_EVENT_CLICKED, counter);
}

void Test_img(void) {
    lv_obj_t *screen = lv_scr_act();
    //lv_obj_t *img = lv_img_create(screen);
    /* PNG 会整张解码到内存；使用与屏幕同尺寸的资源，避免原始大图耗尽内存池。 */
    //lv_img_set_src(img, "A:images/image1.png");
    lv_obj_t *gif = lv_gif_create(screen);
    /* GIF 控件通过 LVGL 定时器逐帧解码和播放。 */
    lv_gif_set_src(gif, "A:images/01.gif");
    lv_obj_center(gif);
}

void Test_font(void) {
    lv_obj_t *scr = lv_scr_act();

    lv_obj_t *box = lv_obj_create(scr);
    lv_obj_set_size(box, 200, 200);
    lv_obj_set_pos(box, 100, 100);

    static lv_style_t style;
    lv_style_init(&style);

    lv_style_set_bg_color(&style, lv_color_hex(0x00ff00));
    lv_obj_add_style(box, &style, 0);

    lv_obj_t *label = lv_label_create(box);
    lv_label_set_text(label, "LongGuan");
}

/*
 * 交互按钮点击事件回调：点击后切换系统状态文本
 */
static void btn_engage_cb(lv_event_t * e)
{
    lv_obj_t * label = (lv_obj_t *)lv_event_get_user_data(e);
    static bool engaged = false;
    engaged = !engaged;
    if(engaged) {
        lv_label_set_text(label, "STATUS: SYSTEM ACTIVE [RUNNING]");
        lv_obj_set_style_text_color(label, lv_color_hex(0xE63946), 0);
    } else {
        lv_label_set_text(label, "STATUS: STANDBY [READY]");
        lv_obj_set_style_text_color(label, lv_color_hex(0x7E8294), 0);
    }
}

/*
 * Test_Index_init
 * 极简大方 · 黑白红三色主题 (Black / White / Crimson)
 * 适配 1024 × 600 分辨率，注重呼吸感与工业科技质感
 *
 * 布局架构:
 *  ┌─────────────────────────────────────────────────────────────────┐
 *  │ Top Nav Bar (1024 × 52px): 极简红标 + 品牌名 + 运行状态/FPS      │
 *  ├──────────────┬──────────────────────────────────────────────────┤
 *  │              │ Upper: 核心能力矩阵 (2 × 2 网格, 308 × 116px)     │
 *  │ Left Hero    │ 01 代码工程   02 图像/LVGL                       │
 *  │ Card         │ 03 深度诊断   04 自动化流水线                    │
 *  │ (316 × 490)  ├──────────────────────────────────────────────────┤
 *  │              │ Lower: 实时系统控制台 (636 × 226px)              │
 *  │              │ 极客终端 Terminal / 状态日志输出                 │
 *  ├──────────────┴──────────────────────────────────────────────────┤
 *  │ Footer (1024 × 30px): 细线底栏 · 系统标识与状态                  │
 *  └─────────────────────────────────────────────────────────────────┘
 */
void Test_Index_init(void)
{
    /* ══════════════════════════════════════════════
     * 1. 黑 · 白 · 红 专属极简色彩规范
     * ══════════════════════════════════════════════ */
    static const uint32_t C_BG         = 0x0A0A0C;  /* 极夜纯粹背景       */
    static const uint32_t C_PANEL      = 0x141418;  /* 核心卡片暗黑底色   */
    static const uint32_t C_PANEL_ALT  = 0x1A1A20;  /* 终端与微型容器底色 */
    static const uint32_t C_BORDER     = 0x282832;  /* 极细微结构边框     */
    static const uint32_t C_BORDER_DIM = 0x1E1E26;  /* 弱对比分割线       */

    static const uint32_t C_RED        = 0xE63946;  /* 标志先锋红 (主强调)*/
    static const uint32_t C_RED_DARK   = 0xB82430;  /* 按压深红           */
    static const uint32_t C_RED_TINT   = 0x2A1215;  /* 红调深色半透明衬底 */

    static const uint32_t C_WHITE      = 0xFFFFFF;  /* 纯白主标题/高亮    */
    static const uint32_t C_TEXT_MAIN  = 0xE0E2EB;  /* 舒适浅白正文       */
    static const uint32_t C_MUTED      = 0x7E8294;  /* 辅助说明灰         */
    static const uint32_t C_MUTED_DARK = 0x4E5060;  /* 弱化标注暗灰       */

    /* 根屏幕容器 */
    lv_obj_t * scr = lv_scr_act();
    lv_obj_set_style_bg_color(scr, lv_color_hex(C_BG), 0);
    lv_obj_clear_flag(scr, LV_OBJ_FLAG_SCROLLABLE);

    /* ══════════════════════════════════════════════
     * 2. 顶部导航与状态栏 (Top Nav: 1024 × 52px)
     * ══════════════════════════════════════════════ */
    lv_obj_t * header = lv_obj_create(scr);
    lv_obj_set_size(header, 1024, 52);
    lv_obj_set_pos(header, 0, 0);
    lv_obj_set_style_bg_color(header, lv_color_hex(C_PANEL), 0);
    lv_obj_set_style_border_width(header, 0, 0);
    lv_obj_set_style_radius(header, 0, 0);
    lv_obj_set_style_pad_all(header, 0, 0);
    lv_obj_clear_flag(header, LV_OBJ_FLAG_SCROLLABLE);

    /* 导航栏底部细线 + 红色强调短线 */
    lv_obj_t * h_line = lv_obj_create(header);
    lv_obj_set_size(h_line, 1024, 1);
    lv_obj_set_pos(h_line, 0, 51);
    lv_obj_set_style_bg_color(h_line, lv_color_hex(C_BORDER), 0);
    lv_obj_set_style_border_width(h_line, 0, 0);

    lv_obj_t * red_accent = lv_obj_create(header);
    lv_obj_set_size(red_accent, 96, 2);
    lv_obj_set_pos(red_accent, 0, 50);
    lv_obj_set_style_bg_color(red_accent, lv_color_hex(C_RED), 0);
    lv_obj_set_style_border_width(red_accent, 0, 0);

    /* 左侧品牌 Badge: 纯红微圆角方块 + 白字 "AI" */
    lv_obj_t * brand_badge = lv_obj_create(header);
    lv_obj_set_size(brand_badge, 32, 26);
    lv_obj_set_pos(brand_badge, 24, 13);
    lv_obj_set_style_bg_color(brand_badge, lv_color_hex(C_RED), 0);
    lv_obj_set_style_border_width(brand_badge, 0, 0);
    lv_obj_set_style_radius(brand_badge, 4, 0);
    lv_obj_set_style_pad_all(brand_badge, 0, 0);

    lv_obj_t * brand_badge_txt = lv_label_create(brand_badge);
    lv_label_set_text(brand_badge_txt, "AI");
    lv_obj_set_style_text_color(brand_badge_txt, lv_color_hex(C_WHITE), 0);
    lv_obj_center(brand_badge_txt);

    /* 品牌英文大标题 */
    lv_obj_t * brand_title = lv_label_create(header);
    lv_label_set_text(brand_title, "ANTIGRAVITY");
    lv_obj_set_style_text_color(brand_title, lv_color_hex(C_WHITE), 0);
    lv_obj_set_pos(brand_title, 66, 17);

    /* 版本次标 */
    lv_obj_t * brand_sub = lv_label_create(header);
    lv_label_set_text(brand_sub, "/  INTELLIGENCE CORE v2.4");
    lv_obj_set_style_text_color(brand_sub, lv_color_hex(C_MUTED), 0);
    lv_obj_set_pos(brand_sub, 186, 17);

    /* 顶部中间系统定位文字 */
    lv_obj_t * center_desc = lv_label_create(header);
    lv_label_set_text(center_desc, "HIGH-PRECISION EMBEDDED AGENT SYSTEM");
    lv_obj_set_style_text_color(center_desc, lv_color_hex(C_MUTED_DARK), 0);
    lv_obj_align(center_desc, LV_ALIGN_CENTER, 40, 0);

    /* 右侧状态指示器 (红色原点 + 文字 + FPS小胶囊) */
    lv_obj_t * status_dot = lv_obj_create(header);
    lv_obj_set_size(status_dot, 8, 8);
    lv_obj_set_pos(status_dot, 846, 22);
    lv_obj_set_style_bg_color(status_dot, lv_color_hex(C_RED), 0);
    lv_obj_set_style_border_width(status_dot, 0, 0);
    lv_obj_set_style_radius(status_dot, LV_RADIUS_CIRCLE, 0);

    lv_obj_t * status_txt = lv_label_create(header);
    lv_label_set_text(status_txt, "ONLINE");
    lv_obj_set_style_text_color(status_txt, lv_color_hex(C_WHITE), 0);
    lv_obj_set_pos(status_txt, 860, 17);

    lv_obj_t * fps_pill = lv_obj_create(header);
    lv_obj_set_size(fps_pill, 68, 24);
    lv_obj_set_pos(fps_pill, 932, 14);
    lv_obj_set_style_bg_color(fps_pill, lv_color_hex(C_PANEL_ALT), 0);
    lv_obj_set_style_border_color(fps_pill, lv_color_hex(C_BORDER), 0);
    lv_obj_set_style_border_width(fps_pill, 1, 0);
    lv_obj_set_style_radius(fps_pill, 4, 0);
    lv_obj_set_style_pad_all(fps_pill, 0, 0);

    lv_obj_t * fps_txt = lv_label_create(fps_pill);
    lv_label_set_text(fps_txt, "60 FPS");
    lv_obj_set_style_text_color(fps_txt, lv_color_hex(C_MUTED), 0);
    lv_obj_center(fps_txt);

    /* ══════════════════════════════════════════════
     * 3. 左侧身份与核心属性专栏 (Hero Card: 316 × 490px)
     * ══════════════════════════════════════════════ */
    lv_obj_t * hero = lv_obj_create(scr);
    lv_obj_set_size(hero, 316, 490);
    lv_obj_set_pos(hero, 24, 68);
    lv_obj_set_style_bg_color(hero, lv_color_hex(C_PANEL), 0);
    lv_obj_set_style_border_color(hero, lv_color_hex(C_BORDER), 0);
    lv_obj_set_style_border_width(hero, 1, 0);
    lv_obj_set_style_radius(hero, 12, 0);
    lv_obj_set_style_pad_all(hero, 0, 0);
    lv_obj_clear_flag(hero, LV_OBJ_FLAG_SCROLLABLE);

    /* 头像外层红色光环微圆角 */
    lv_obj_t * avatar_ring = lv_obj_create(hero);
    lv_obj_set_size(avatar_ring, 82, 82);
    lv_obj_align(avatar_ring, LV_ALIGN_TOP_MID, 0, 26);
    lv_obj_set_style_bg_color(avatar_ring, lv_color_hex(C_RED_TINT), 0);
    lv_obj_set_style_border_color(avatar_ring, lv_color_hex(C_RED), 0);
    lv_obj_set_style_border_width(avatar_ring, 2, 0);
    lv_obj_set_style_radius(avatar_ring, LV_RADIUS_CIRCLE, 0);
    lv_obj_clear_flag(avatar_ring, LV_OBJ_FLAG_SCROLLABLE);

    /* 头像内芯深色科技符号 */
    lv_obj_t * avatar_icon = lv_label_create(avatar_ring);
    lv_label_set_text(avatar_icon, "✦");
    lv_obj_set_style_text_color(avatar_icon, lv_color_hex(C_RED), 0);
    lv_obj_center(avatar_icon);

    /* 名称大字 */
    lv_obj_t * hero_name = lv_label_create(hero);
    lv_label_set_text(hero_name, "Antigravity");
    lv_obj_set_style_text_color(hero_name, lv_color_hex(C_WHITE), 0);
    lv_obj_align(hero_name, LV_ALIGN_TOP_MID, 0, 118);

    /* 红黑胶囊徽章 */
    lv_obj_t * hero_tag = lv_obj_create(hero);
    lv_obj_set_size(hero_tag, 160, 24);
    lv_obj_align(hero_tag, LV_ALIGN_TOP_MID, 0, 146);
    lv_obj_set_style_bg_color(hero_tag, lv_color_hex(C_RED_TINT), 0);
    lv_obj_set_style_border_color(hero_tag, lv_color_hex(C_RED), 0);
    lv_obj_set_style_border_width(hero_tag, 1, 0);
    lv_obj_set_style_radius(hero_tag, 12, 0);
    lv_obj_set_style_pad_all(hero_tag, 0, 0);

    lv_obj_t * hero_tag_txt = lv_label_create(hero_tag);
    lv_label_set_text(hero_tag_txt, "GOOGLE DEEPMIND");
    lv_obj_set_style_text_color(hero_tag_txt, lv_color_hex(C_RED), 0);
    lv_obj_center(hero_tag_txt);

    /* 简明介绍段落 */
    lv_obj_t * hero_intro = lv_label_create(hero);
    lv_label_set_long_mode(hero_intro, LV_LABEL_LONG_WRAP);
    lv_obj_set_width(hero_intro, 260);
    lv_label_set_text(hero_intro,
        "下一代自主智能工程伙伴。\n"
        "专为嵌入式架构、C/C++底层驱动\n"
        "与 LVGL 高性能图形界面量身打造。");
    lv_obj_set_style_text_color(hero_intro, lv_color_hex(C_TEXT_MAIN), 0);
    lv_obj_set_style_text_align(hero_intro, LV_TEXT_ALIGN_CENTER, 0);
    lv_obj_align(hero_intro, LV_ALIGN_TOP_MID, 0, 184);

    /* 分割线 */
    lv_obj_t * sep_line = lv_obj_create(hero);
    lv_obj_set_size(sep_line, 268, 1);
    lv_obj_align(sep_line, LV_ALIGN_TOP_MID, 0, 252);
    lv_obj_set_style_bg_color(sep_line, lv_color_hex(C_BORDER_DIM), 0);
    lv_obj_set_style_border_width(sep_line, 0, 0);

    /* 横向三联核心指标块 (Metrics) */
    static const struct {
        const char * val;
        const char * key;
        bool highlight;
    } metrics[] = {
        {"<15ms", "LATENCY", true},
        {"99.9%", "UPTIME",  false},
        {"v8.2",  "LVGL",    false},
    };

    int mb_w = 82, mb_h = 58;
    int mb_start_x = 24;
    for(int i = 0; i < 3; i++) {
        lv_obj_t * mb = lv_obj_create(hero);
        lv_obj_set_size(mb, mb_w, mb_h);
        lv_obj_set_pos(mb, mb_start_x + i * 93, 266);
        lv_obj_set_style_bg_color(mb, lv_color_hex(C_PANEL_ALT), 0);
        lv_obj_set_style_border_color(mb, lv_color_hex(C_BORDER), 0);
        lv_obj_set_style_border_width(mb, 1, 0);
        lv_obj_set_style_radius(mb, 6, 0);
        lv_obj_set_style_pad_all(mb, 0, 0);
        lv_obj_clear_flag(mb, LV_OBJ_FLAG_SCROLLABLE);

        lv_obj_t * mv = lv_label_create(mb);
        lv_label_set_text(mv, metrics[i].val);
        lv_obj_set_style_text_color(mv, lv_color_hex(metrics[i].highlight ? C_RED : C_WHITE), 0);
        lv_obj_align(mv, LV_ALIGN_CENTER, 0, -8);

        lv_obj_t * mk = lv_label_create(mb);
        lv_label_set_text(mk, metrics[i].key);
        lv_obj_set_style_text_color(mk, lv_color_hex(C_MUTED_DARK), 0);
        lv_obj_align(mk, LV_ALIGN_CENTER, 0, 12);
    }

    /* 架构标签组 */
    static const char * sys_tags[] = {"Linux FB", "ARM64", "Touch Evdev"};
    for(int t = 0; t < 3; t++) {
        lv_obj_t * stag = lv_obj_create(hero);
        lv_obj_set_size(stag, 84, 24);
        lv_obj_set_pos(stag, mb_start_x + t * 93, 340);
        lv_obj_set_style_bg_color(stag, lv_color_hex(C_PANEL_ALT), 0);
        lv_obj_set_style_border_color(stag, lv_color_hex(C_BORDER_DIM), 0);
        lv_obj_set_style_border_width(stag, 1, 0);
        lv_obj_set_style_radius(stag, 4, 0);
        lv_obj_set_style_pad_all(stag, 0, 0);

        lv_obj_t * stxt = lv_label_create(stag);
        lv_label_set_text(stxt, sys_tags[t]);
        lv_obj_set_style_text_color(stxt, lv_color_hex(C_MUTED), 0);
        lv_obj_center(stxt);
    }

    /* 交互操作按钮 (醒目先锋红) */
    lv_obj_t * btn_engage = lv_btn_create(hero);
    lv_obj_set_size(btn_engage, 268, 44);
    lv_obj_align(btn_engage, LV_ALIGN_TOP_MID, 0, 386);
    lv_obj_set_style_bg_color(btn_engage, lv_color_hex(C_RED), 0);
    lv_obj_set_style_bg_color(btn_engage, lv_color_hex(C_RED_DARK), LV_STATE_PRESSED);
    lv_obj_set_style_radius(btn_engage, 8, 0);
    lv_obj_set_style_shadow_width(btn_engage, 0, 0);

    lv_obj_t * btn_lbl = lv_label_create(btn_engage);
    lv_label_set_text(btn_lbl, "✦  ENGAGE SYSTEM");
    lv_obj_set_style_text_color(btn_lbl, lv_color_hex(C_WHITE), 0);
    lv_obj_center(btn_lbl);

    /* 按钮下方的状态提示 */
    lv_obj_t * hero_stat_lbl = lv_label_create(hero);
    lv_label_set_text(hero_stat_lbl, "STATUS: STANDBY [READY]");
    lv_obj_set_style_text_color(hero_stat_lbl, lv_color_hex(C_MUTED), 0);
    lv_obj_align(hero_stat_lbl, LV_ALIGN_TOP_MID, 0, 446);

    /* 绑定按钮点击事件 */
    lv_obj_add_event_cb(btn_engage, btn_engage_cb, LV_EVENT_CLICKED, hero_stat_lbl);

    /* ══════════════════════════════════════════════
     * 4. 右侧上部: 2 × 2 核心能力矩阵 (308 × 116px)
     * ══════════════════════════════════════════════ */
    static const struct {
        const char * num;
        const char * title;
        const char * desc;
    } cap_list[4] = {
        {"01", "CODE INTELLIGENCE",  "C/C++、Python 极速生成与重构\n针对嵌入式硬件进行零开销性能优化"},
        {"02", "GRAPHICS & LVGL",    "深度集成 LVGL 8.2 框架机制\n提供响应式布局、平滑转场与动效呈现"},
        {"03", "DEBUG & PROFILING",  "多线程竞态排查与内存泄漏诊断\n精准分析 GDB 堆栈及系统异常信号"},
        {"04", "PIPELINE AUTOMATION","构建脚本、交叉编译与固件自动化\n保障全流程高可靠性闭环交付"},
    };

    int card_w = 308, card_h = 116;
    int gap_x = 20, gap_y = 14;
    int base_x = 360, base_y = 68;

    for(int idx = 0; idx < 4; idx++) {
        int r = idx / 2;
        int c = idx % 2;
        int cx = base_x + c * (card_w + gap_x);
        int cy = base_y + r * (card_h + gap_y);

        lv_obj_t * card = lv_obj_create(scr);
        lv_obj_set_size(card, card_w, card_h);
        lv_obj_set_pos(card, cx, cy);
        lv_obj_set_style_bg_color(card, lv_color_hex(C_PANEL), 0);
        lv_obj_set_style_border_color(card, lv_color_hex(C_BORDER), 0);
        lv_obj_set_style_border_width(card, 1, 0);
        lv_obj_set_style_radius(card, 10, 0);
        lv_obj_set_style_pad_all(card, 0, 0);
        lv_obj_clear_flag(card, LV_OBJ_FLAG_SCROLLABLE);

        /* 左侧先锋红垂直条 */
        lv_obj_t * c_bar = lv_obj_create(card);
        lv_obj_set_size(c_bar, 3, 76);
        lv_obj_set_pos(c_bar, 12, 20);
        lv_obj_set_style_bg_color(c_bar, lv_color_hex(C_RED), 0);
        lv_obj_set_style_border_width(c_bar, 0, 0);
        lv_obj_set_style_radius(c_bar, 2, 0);

        /* 红色数字索引标号 */
        lv_obj_t * c_num = lv_label_create(card);
        lv_label_set_text(c_num, cap_list[idx].num);
        lv_obj_set_style_text_color(c_num, lv_color_hex(C_RED), 0);
        lv_obj_set_pos(c_num, 24, 16);

        /* 纯白模块标题 */
        lv_obj_t * c_tit = lv_label_create(card);
        lv_label_set_text(c_tit, cap_list[idx].title);
        lv_obj_set_style_text_color(c_tit, lv_color_hex(C_WHITE), 0);
        lv_obj_set_pos(c_tit, 52, 16);

        /* 正文内容 */
        lv_obj_t * c_dsc = lv_label_create(card);
        lv_label_set_long_mode(c_dsc, LV_LABEL_LONG_WRAP);
        lv_obj_set_width(c_dsc, 260);
        lv_label_set_text(c_dsc, cap_list[idx].desc);
        lv_obj_set_style_text_color(c_dsc, lv_color_hex(C_MUTED), 0);
        lv_obj_set_pos(c_dsc, 24, 48);
    }

    /* ══════════════════════════════════════════════
     * 5. 右侧下部: 实时系统终端控制台 (636 × 226px)
     * ══════════════════════════════════════════════ */
    lv_obj_t * term = lv_obj_create(scr);
    lv_obj_set_size(term, 636, 230);
    lv_obj_set_pos(term, 360, 328);
    lv_obj_set_style_bg_color(term, lv_color_hex(0x0E0E12), 0);
    lv_obj_set_style_border_color(term, lv_color_hex(C_BORDER), 0);
    lv_obj_set_style_border_width(term, 1, 0);
    lv_obj_set_style_radius(term, 10, 0);
    lv_obj_set_style_pad_all(term, 0, 0);
    lv_obj_clear_flag(term, LV_OBJ_FLAG_SCROLLABLE);

    /* 终端标题栏 (高 32px) */
    lv_obj_t * term_bar = lv_obj_create(term);
    lv_obj_set_size(term_bar, 636, 32);
    lv_obj_set_pos(term_bar, 0, 0);
    lv_obj_set_style_bg_color(term_bar, lv_color_hex(C_PANEL_ALT), 0);
    lv_obj_set_style_border_width(term_bar, 0, 0);
    lv_obj_set_style_radius(term_bar, 0, 0);
    lv_obj_set_style_pad_all(term_bar, 0, 0);

    /* 3 个红白灰控制小圆点 */
    static const uint32_t dot_colors[] = {0xE63946, 0xFFFFFF, 0x545766};
    for(int d = 0; d < 3; d++) {
        lv_obj_t * td = lv_obj_create(term_bar);
        lv_obj_set_size(td, 8, 8);
        lv_obj_set_pos(td, 14 + d * 14, 12);
        lv_obj_set_style_bg_color(td, lv_color_hex(dot_colors[d]), 0);
        lv_obj_set_style_border_width(td, 0, 0);
        lv_obj_set_style_radius(td, LV_RADIUS_CIRCLE, 0);
    }

    lv_obj_t * term_title = lv_label_create(term_bar);
    lv_label_set_text(term_title, "terminal://antigravity-daemon.log");
    lv_obj_set_style_text_color(term_title, lv_color_hex(C_MUTED), 0);
    lv_obj_align(term_title, LV_ALIGN_CENTER, 0, 0);

    lv_obj_t * term_type = lv_label_create(term_bar);
    lv_label_set_text(term_type, "BASH / 64-BIT");
    lv_obj_set_style_text_color(term_type, lv_color_hex(C_MUTED_DARK), 0);
    lv_obj_align(term_type, LV_ALIGN_RIGHT_MID, -14, 0);

    /* 终端日志内容 */
    static const struct {
        const char * prefix;
        const char * msg;
        uint32_t color;
    } logs[] = {
        {"[0.001s] ", "FBDEV driver bound: /dev/fb0 at 1024x600, 32bpp truecolor", 0x7E8294},
        {"[0.014s] ", "Event device /dev/input/event0 registered as primary touch input", 0x7E8294},
        {"[0.042s] ", "LVGL 8.2 graphics kernel ready | Render pipeline initialized", 0xE0E2EB},
        {"[ACTIVE] ", "Neural Dispatch Engine linked. Status: ALL SYSTEMS NOMINAL", 0xE63946},
    };

    for(int l = 0; l < 4; l++) {
        lv_obj_t * l_line = lv_label_create(term);
        lv_label_set_text_fmt(l_line, "%s%s", logs[l].prefix, logs[l].msg);
        lv_obj_set_style_text_color(l_line, lv_color_hex(logs[l].color), 0);
        lv_obj_set_pos(l_line, 16, 44 + l * 32);
    }

    /* 终端最后一行活动命令提示符 + 红色闪烁块光标 */
    lv_obj_t * prompt = lv_label_create(term);
    lv_label_set_text(prompt, "antigravity@core:~$ ./execute_agent --stream");
    lv_obj_set_style_text_color(prompt, lv_color_hex(C_WHITE), 0);
    lv_obj_set_pos(prompt, 16, 178);

    lv_obj_t * cursor = lv_obj_create(term);
    lv_obj_set_size(cursor, 8, 14);
    lv_obj_set_pos(cursor, 372, 179);
    lv_obj_set_style_bg_color(cursor, lv_color_hex(C_RED), 0);
    lv_obj_set_style_border_width(cursor, 0, 0);
    lv_obj_set_style_radius(cursor, 1, 0);

    /* ══════════════════════════════════════════════
     * 6. 底部状态 Footer (1024 × 30px)
     * ══════════════════════════════════════════════ */
    lv_obj_t * footer = lv_obj_create(scr);
    lv_obj_set_size(footer, 1024, 30);
    lv_obj_set_pos(footer, 0, 570);
    lv_obj_set_style_bg_color(footer, lv_color_hex(C_BG), 0);
    lv_obj_set_style_border_color(footer, lv_color_hex(C_BORDER_DIM), 0);
    lv_obj_set_style_border_width(footer, 1, 0);
    lv_obj_set_style_radius(footer, 0, 0);
    lv_obj_set_style_pad_all(footer, 0, 0);
    lv_obj_clear_flag(footer, LV_OBJ_FLAG_SCROLLABLE);

    lv_obj_t * f_left = lv_label_create(footer);
    lv_label_set_text(f_left, "ANTIGRAVITY SYSTEM  ·  PRECISION ARCHITECTURE  ·  ALL SUBSYSTEMS NOMINAL");
    lv_obj_set_style_text_color(f_left, lv_color_hex(C_MUTED_DARK), 0);
    lv_obj_align(f_left, LV_ALIGN_LEFT_MID, 24, 0);

    lv_obj_t * f_right = lv_label_create(footer);
    lv_label_set_text(f_right, "1024 × 600 FBDEV  |  READY");
    lv_obj_set_style_text_color(f_right, lv_color_hex(C_MUTED), 0);
    lv_obj_align(f_right, LV_ALIGN_RIGHT_MID, -24, 0);
}
