#include "ink_app.h"
#include "ink_model.h"
#include "ink_remote.h"
#include "fonts/ink_fonts.h"
#include <stdio.h>
#include <string.h>
#include <time.h>

#define BG       0xF6F5F0
#define SIDEBAR  0xECECE5
#define WHITE    0xFFFFFF
#define INK      0x252C27
#define MUTED    0x73796F
#define LINE     0xDFE2D9
#define RED      0xB34C3C
#define RED_WASH 0xF7EBE6
#define GREEN    0x526952
#define GREEN_BG 0xEAF0E6
#define FONT_S   (&ink_font_14)
#define FONT_M   (&ink_font_18)
#define FONT_L   (&ink_font_22)
#define FONT_XL  (&ink_font_28)

static lv_obj_t * root;
static lv_obj_t * stage;
static lv_obj_t * body;
static lv_obj_t * nav[INK_PAGE_COUNT];
static lv_obj_t * overlay;
static lv_obj_t * editor_title;
static lv_obj_t * editor_due;
static lv_obj_t * editor_priority;
static lv_obj_t * keyboard;
static lv_obj_t * ai_input;
static lv_obj_t * source_footer;
static lv_obj_t * toast;
static lv_timer_t * toast_timer;
static ink_page_t page;
static bool dirty;
static unsigned filter;
static bool high_only;
static unsigned task_page;
static unsigned example_index;
static uint32_t editing_id;
static bool delete_pending;
static bool show_last_frame;
static char ai_text[320];
static char date_text[64];
static char date_short[32];
static char weekday[24];

typedef struct { char name[40]; lv_obj_t * obj; } control_t;
static control_t controls[160];
static unsigned control_count;
/* LVGL 8.2 dereferences transition descriptors; use an empty descriptor, not NULL. */
static const lv_style_prop_t no_transition_props[] = {0};
static const lv_style_transition_dsc_t no_transition = {.props = no_transition_props};

static const char * titles[] = {"今日概览", "任务清单", "智能录入", "墨水屏预览", "设备与同步"};
static const char * subtitles[] = {
    "慢一点，看清今天真正重要的事。",
    "每件事都有去处，每一步都看得见。",
    "先理解，再确认，让每次安排都有依据。",
    "为低频阅读而设计，让任务安静地留在桌面。",
    "分别查看任务保存、画面下载与终端显示状态。"
};
static const char * nav_symbols[] = {LV_SYMBOL_HOME, LV_SYMBOL_LIST, LV_SYMBOL_EDIT, LV_SYMBOL_IMAGE, LV_SYMBOL_SETTINGS};

static void bind_control(const char * name, lv_obj_t * obj)
{
    if(control_count >= sizeof(controls) / sizeof(controls[0])) return;
    snprintf(controls[control_count].name, sizeof(controls[control_count].name), "%s", name);
    controls[control_count++].obj = obj;
}

lv_obj_t * ink_app_control(const char * name)
{
    for(unsigned i = control_count; i > 0; --i)
        if(!strcmp(controls[i - 1].name, name)) return controls[i - 1].obj;
    return NULL;
}

static lv_obj_t * box(lv_obj_t * parent, int x, int y, int w, int h, uint32_t color, int radius)
{
    lv_obj_t * obj = lv_obj_create(parent);
    lv_obj_remove_style_all(obj);
    lv_obj_set_pos(obj, x, y);
    lv_obj_set_size(obj, w, h);
    lv_obj_set_style_bg_color(obj, lv_color_hex(color), 0);
    lv_obj_set_style_bg_opa(obj, LV_OPA_COVER, 0);
    lv_obj_set_style_radius(obj, radius, 0);
    lv_obj_clear_flag(obj, LV_OBJ_FLAG_SCROLLABLE);
    return obj;
}

static lv_obj_t * card(lv_obj_t * parent, int x, int y, int w, int h)
{
    lv_obj_t * obj = box(parent, x, y, w, h, WHITE, 12);
    lv_obj_set_style_border_color(obj, lv_color_hex(LINE), 0);
    lv_obj_set_style_border_width(obj, 1, 0);
    return obj;
}

static lv_obj_t * label(lv_obj_t * parent, int x, int y, int w,
                        const char * text, const lv_font_t * font, uint32_t color)
{
    lv_obj_t * obj = lv_label_create(parent);
    lv_obj_remove_style_all(obj);
    lv_obj_set_pos(obj, x, y);
    lv_obj_set_width(obj, w);
    lv_obj_set_style_text_font(obj, font, 0);
    lv_obj_set_style_text_color(obj, lv_color_hex(color), 0);
    lv_obj_set_style_text_line_space(obj, 3, 0);
    lv_label_set_text(obj, text);
    lv_obj_clear_flag(obj, LV_OBJ_FLAG_CLICKABLE);
    return obj;
}

static lv_obj_t * single(lv_obj_t * parent, int x, int y, int w,
                         const char * text, const lv_font_t * font, uint32_t color)
{
    lv_obj_t * obj = label(parent, x, y, w, text, font, color);
    lv_label_set_long_mode(obj, LV_LABEL_LONG_DOT);
    lv_obj_set_height(obj, font->line_height);
    return obj;
}

static void rule(lv_obj_t * parent, int x, int y, int w)
{
    box(parent, x, y, w, 1, LINE, 0);
}

static lv_obj_t * button(lv_obj_t * parent, int x, int y, int w, int h,
                         const char * text, bool primary, lv_event_cb_t cb,
                         void * data, const char * name)
{
    lv_obj_t * obj = lv_btn_create(parent);
    lv_obj_remove_style_all(obj);
    lv_obj_set_pos(obj, x, y);
    lv_obj_set_size(obj, w, h);
    lv_obj_set_style_radius(obj, 8, 0);
    lv_obj_set_style_bg_color(obj, lv_color_hex(primary ? INK : SIDEBAR), 0);
    lv_obj_set_style_bg_opa(obj, LV_OPA_COVER, 0);
    lv_obj_set_style_bg_color(obj, lv_color_hex(primary ? 0x414B43 : 0xDEE1D7), LV_STATE_PRESSED);
    lv_obj_set_style_bg_opa(obj, LV_OPA_50, LV_STATE_DISABLED);
    lv_obj_clear_flag(obj, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_t * txt = single(obj, 0, 0, w - 12, text, FONT_M, primary ? WHITE : INK);
    lv_obj_set_style_text_align(txt, LV_TEXT_ALIGN_CENTER, 0);
    lv_obj_center(txt);
    if(cb) lv_obj_add_event_cb(obj, cb, LV_EVENT_CLICKED, data);
    if(name) bind_control(name, obj);
    return obj;
}

static void chip(lv_obj_t * parent, int x, int y, int w, const char * text, uint32_t fg, uint32_t bg)
{
    lv_obj_t * pill = box(parent, x, y, w, 27, bg, 6);
    lv_obj_t * txt = single(pill, 0, 3, w, text, FONT_S, fg);
    lv_obj_set_style_text_align(txt, LV_TEXT_ALIGN_CENTER, 0);
}

static void close_toast(lv_timer_t * timer)
{
    (void)timer;
    if(toast) lv_obj_del(toast);
    toast = NULL;
    toast_timer = NULL;
}

static void notify(const char * text)
{
    if(toast_timer) lv_timer_del(toast_timer);
    if(toast) lv_obj_del(toast);
    toast = box(root, 250, 514, 710, 48, INK, 9);
    lv_obj_t * txt = single(toast, 15, 12, 680, text, FONT_M, WHITE);
    lv_obj_set_style_text_align(txt, LV_TEXT_ALIGN_CENTER, 0);
    toast_timer = lv_timer_create(close_toast, 3200, NULL);
    lv_timer_set_repeat_count(toast_timer, 1);
}

static void navigate(lv_event_t * e)
{
    ink_app_show((ink_page_t)(uintptr_t)lv_event_get_user_data(e));
}

static void go_assistant(lv_event_t * e) { (void)e; ink_app_show(INK_PAGE_ASSISTANT); }
static void go_tasks(lv_event_t * e) { (void)e; ink_app_show(INK_PAGE_TASKS); }
static void go_paper(lv_event_t * e) { (void)e; ink_app_show(INK_PAGE_PAPER); }

static void sync_clicked(lv_event_t * e)
{
    (void)e;
    ink_result_t result = ink_model_sync(lv_tick_get());
    dirty = true;
    if(result != INK_OK) notify(ink_model_error(result));
}

static void toggle_task(lv_event_t * e)
{
    uint32_t id = (uint32_t)(uintptr_t)lv_event_get_user_data(e);
    ink_result_t result = ink_model_toggle(id);
    dirty = true;
    notify(result == INK_OK ? "任务状态已更新，墨水屏目标画面已联动" : ink_model_error(result));
}

static void close_modal(void)
{
    if(keyboard) { lv_obj_del_async(keyboard); keyboard = NULL; }
    if(overlay) lv_obj_del_async(overlay);
    overlay = NULL;
    editor_title = editor_due = editor_priority = NULL;
    dirty = true;
}

static void cancel_editor(lv_event_t * e) { (void)e; close_modal(); }

static void keyboard_event(lv_event_t * e)
{
    if(lv_event_get_code(e) == LV_EVENT_READY || lv_event_get_code(e) == LV_EVENT_CANCEL) {
        lv_obj_del_async(keyboard);
        keyboard = NULL;
    }
}

static void show_keyboard(lv_event_t * e)
{
    lv_obj_t * area = lv_event_get_user_data(e);
    if(!area) area = ai_input;
    if(!area) return;
    if(keyboard) { lv_keyboard_set_textarea(keyboard, area); return; }
    keyboard = lv_keyboard_create(root);
    lv_obj_set_size(keyboard, 1024, 208);
    lv_obj_set_pos(keyboard, 0, 392);
    lv_keyboard_set_textarea(keyboard, area);
    lv_obj_add_event_cb(keyboard, keyboard_event, LV_EVENT_ALL, NULL);
    if(overlay) lv_obj_set_y(lv_obj_get_child(overlay, 0), 20);
}

static lv_obj_t * textarea(lv_obj_t * parent, int x, int y, int w, int h, const char * text)
{
    lv_obj_t * area = lv_textarea_create(parent);
    lv_obj_set_pos(area, x, y);
    lv_obj_set_size(area, w, h);
    lv_obj_set_style_bg_color(area, lv_color_hex(BG), 0);
    lv_obj_set_style_border_color(area, lv_color_hex(LINE), 0);
    lv_obj_set_style_border_width(area, 1, 0);
    lv_obj_set_style_border_color(area, lv_color_hex(GREEN), LV_STATE_FOCUSED);
    lv_obj_set_style_radius(area, 8, 0);
    lv_obj_set_style_text_font(area, FONT_M, 0);
    lv_obj_set_style_text_color(area, lv_color_hex(INK), 0);
    lv_obj_set_style_pad_all(area, 12, 0);
    lv_textarea_set_max_length(area, 80);
    lv_textarea_set_text(area, text);
    lv_textarea_set_cursor_pos(area, LV_TEXTAREA_CURSOR_LAST);
    lv_obj_set_style_opa(area, LV_OPA_TRANSP, LV_PART_CURSOR);
    return area;
}

static void save_editor(lv_event_t * e)
{
    (void)e;
    static const int due_values[] = {0, 1, 7, 99};
    const ink_task_t * task = ink_model_task(editing_id);
    unsigned selected = lv_dropdown_get_selected(editor_due);
    int due = selected < 4 ? due_values[selected] : task ? task->due : 99;
    ink_result_t result = editing_id ?
        ink_model_edit(editing_id, lv_textarea_get_text(editor_title), due, lv_obj_has_state(editor_priority, LV_STATE_CHECKED)) :
        ink_model_add(lv_textarea_get_text(editor_title), due, lv_obj_has_state(editor_priority, LV_STATE_CHECKED));
    if(result == INK_OK || result == INK_UNCHANGED) close_modal();
    notify(ink_model_error(result));
}

static void use_template(lv_event_t * e)
{
    lv_textarea_set_text(editor_title, (const char *)lv_event_get_user_data(e));
}

static void delete_editor(lv_event_t * e)
{
    if(!delete_pending) {
        delete_pending = true;
        lv_obj_t * btn = lv_event_get_target(e);
        lv_label_set_text(lv_obj_get_child(btn, 0), "确认删除");
        lv_obj_set_style_bg_color(btn, lv_color_hex(RED_WASH), 0);
        lv_obj_set_style_text_color(lv_obj_get_child(btn, 0), lv_color_hex(RED), 0);
        lv_obj_add_state(editor_title, LV_STATE_DISABLED);
        lv_obj_add_flag(ink_app_control("editor-save"), LV_OBJ_FLAG_HIDDEN);
        lv_obj_t * heading = ink_app_control("editor-heading");
        lv_label_set_text(heading, "确定删除这条任务？");
        bind_control("editor-delete-confirm", btn);
        return;
    }
    ink_result_t result = ink_model_delete(editing_id);
    close_modal();
    notify(result == INK_OK ? "任务已从本地演示中删除" : ink_model_error(result));
}

static void open_editor(lv_event_t * e)
{
    if(overlay) return;
    editing_id = e ? (uint32_t)(uintptr_t)lv_event_get_user_data(e) : 0;
    const ink_task_t * task = ink_model_task(editing_id);
    delete_pending = false;
    overlay = box(root, 0, 0, 1024, 600, 0x172019, 0);
    lv_obj_set_style_bg_opa(overlay, LV_OPA_50, 0);
    lv_obj_t * modal = card(overlay, 202, 80, 620, 360);
    bind_control("editor-heading", label(modal, 24, 16, 470, task ? "编辑任务" : "添加一件重要的事", FONT_L, INK));
    button(modal, 540, 14, 56, 38, "关闭", false, cancel_editor, NULL, "editor-close");
    editor_title = textarea(modal, 24, 66, 572, 68, task ? task->title : "");
    lv_textarea_set_placeholder_text(editor_title, "任务标题，最多 80 字");
    bind_control("editor-title", editor_title);
    label(modal, 24, 144, 270, "快速填入中文示例", FONT_S, MUTED);
    button(modal, 24, 172, 252, 36, "测试墨水屏中文显示", false, use_template, "测试墨水屏中文显示", "editor-template");
    button(modal, 288, 172, 208, 36, "记录毕业设计进度", false, use_template, "记录毕业设计进度", NULL);
    button(modal, 508, 172, 88, 36, "键盘", false, show_keyboard, editor_title, "editor-keyboard");
    label(modal, 24, 224, 80, "截止日期", FONT_S, MUTED);
    editor_due = lv_dropdown_create(modal);
    lv_obj_set_pos(editor_due, 110, 218);
    lv_obj_set_size(editor_due, 198, 42);
    lv_obj_set_style_text_font(editor_due, FONT_M, 0);
    lv_dropdown_set_options(editor_due, task && task->due == -1 ? "今天\n明天\n一周后\n未设截止\n昨天" : "今天\n明天\n一周后\n未设截止");
    lv_obj_set_style_text_font(lv_dropdown_get_list(editor_due), FONT_M, 0);
    lv_obj_set_style_text_color(editor_due, lv_color_hex(INK), 0);
    if(task) lv_dropdown_set_selected(editor_due, task->due == -1 ? 4 : task->due == 0 ? 0 : task->due == 1 ? 1 : task->due == 7 ? 2 : 3);
    editor_priority = lv_checkbox_create(modal);
    lv_obj_set_pos(editor_priority, 362, 226);
    lv_checkbox_set_text(editor_priority, "高优先级");
    lv_obj_set_style_text_font(editor_priority, FONT_M, 0);
    lv_obj_set_style_border_color(editor_priority, lv_color_hex(LINE), LV_PART_INDICATOR);
    lv_obj_set_style_bg_color(editor_priority, lv_color_hex(RED), LV_PART_INDICATOR | LV_STATE_CHECKED);
    if(task && task->high) lv_obj_add_state(editor_priority, LV_STATE_CHECKED);
    rule(modal, 24, 280, 572);
    if(task) button(modal, 24, 298, 118, 42, "删除任务", false, delete_editor, NULL, "editor-delete");
    else label(modal, 24, 308, 270, "演示任务仅保留在本次运行中", FONT_S, MUTED);
    button(modal, 350, 298, 110, 42, "取消", false, cancel_editor, NULL, "editor-cancel");
    button(modal, 472, 298, 124, 42, "保存任务", true, save_editor, NULL, "editor-save");
}

static void task_row(lv_obj_t * parent, const ink_task_t * task, int y, int w, bool compact)
{
    lv_obj_t * check = button(parent, 14, y + 9, 36, 36, "", false, toggle_task, (void *)(uintptr_t)task->id, NULL);
    lv_obj_set_style_bg_opa(check, LV_OPA_TRANSP, 0);
    lv_obj_t * mark = box(check, 7, 7, 22, 22, task->done ? GREEN : WHITE, 6);
    lv_obj_set_style_border_width(mark, task->done ? 0 : 1, 0);
    lv_obj_set_style_border_color(mark, lv_color_hex(0xB8C0B2), 0);
    lv_obj_clear_flag(mark, LV_OBJ_FLAG_CLICKABLE);
    if(task->done) {
        lv_obj_t * tick = label(mark, 0, 1, 22, LV_SYMBOL_OK, &lv_font_montserrat_14, WHITE);
        lv_obj_set_style_text_align(tick, LV_TEXT_ALIGN_CENTER, 0);
    }
    char name[40];
    snprintf(name, sizeof(name), "task-toggle-%u", task->id);
    bind_control(name, check);
    lv_obj_t * edit = button(parent, 57, y + 1, compact ? w - 148 : w - 326, 52, "", false, open_editor, (void *)(uintptr_t)task->id, NULL);
    lv_obj_set_style_bg_opa(edit, LV_OPA_TRANSP, 0);
    lv_obj_t * title = single(edit, 0, 14, compact ? w - 148 : w - 326, task->title, FONT_M, task->done ? MUTED : INK);
    if(task->done) lv_obj_set_style_text_decor(title, LV_TEXT_DECOR_STRIKETHROUGH, 0);
    snprintf(name, sizeof(name), "task-edit-%u", task->id);
    bind_control(name, edit);
    if(compact) {
        chip(parent, w - 78, y + 14, 60, task->high ? "优先" : ink_model_due(task->due), task->high ? RED : MUTED, task->high ? RED_WASH : BG);
    }
    else {
        single(parent, w - 245, y + 16, 90, ink_model_due(task->due), FONT_S, task->due < 0 && !task->done ? RED : MUTED);
        chip(parent, w - 148, y + 13, 76, task->high ? "高优先级" : "普通", task->high ? RED : MUTED, task->high ? RED_WASH : BG);
        button(parent, w - 57, y + 8, 42, 38, ">", false, open_editor, (void *)(uintptr_t)task->id, NULL);
    }
}

static unsigned pending_count(void)
{
    unsigned count = 0;
    const ink_model_t * m = ink_model_get();
    for(unsigned i = 0; i < m->count; ++i) if(!m->tasks[i].done) ++count;
    return count;
}

static void overview(void)
{
    const ink_model_t * m = ink_model_get();
    unsigned pending = pending_count();
    lv_obj_t * hero = box(body, 0, 0, 496, 174, INK, 12);
    label(hero, 24, 16, 320, date_text, FONT_S, 0xCED5C9);
    label(hero, 24, 50, 330, "把重要的事，\n留在眼前。", FONT_XL, WHITE);
    char number[16];
    snprintf(number, sizeof(number), "%02u", pending);
    label(hero, 370, 53, 100, number, &lv_font_montserrat_48, 0xF1E7D5);
    label(hero, 381, 113, 80, "项待完成", FONT_S, 0xCED5C9);
    box(hero, 24, 151, 316, 3, 0x536052, 1);
    if(m->count) box(hero, 24, 151, (int)(316 * (m->count - pending) / m->count), 3, 0xD4DEC8, 1);

    lv_obj_t * terminal = card(body, 514, 0, 262, 174);
    label(terminal, 20, 16, 220, "桌面上的另一块留白", FONT_S, MUTED);
    label(terminal, 20, 49, 225, m->offline ? "离线画面仍保留" : m->has_displayed ? "演示画面已就绪" : "等待首次同步", FONT_L, INK);
    label(terminal, 20, 85, 222, "黑 · 白 · 红 / 低频更新", FONT_S, MUTED);
    button(terminal, 20, 119, 222, 38, "查看墨水屏  >", false, go_paper, NULL, "overview-paper");

    label(body, 0, 196, 330, "今天，先做这几件", FONT_L, INK);
    button(body, 366, 194, 130, 36, "全部任务  >", false, go_tasks, NULL, "overview-tasks");
    lv_obj_t * list = card(body, 0, 246, 496, 166);
    unsigned row = 0;
    for(unsigned i = 0; i < m->count && row < 3; ++i) {
        if(m->tasks[i].done || m->tasks[i].due != 0) continue;
        task_row(list, &m->tasks[i], (int)row * 55, 496, true);
        if(row < 2) rule(list, 16, (int)(row + 1) * 55, 464);
        ++row;
    }
    if(!row) label(list, 24, 54, 440, "今天的任务已完成，留一点时间给自己。", FONT_M, GREEN);

    lv_obj_t * quick = card(body, 514, 196, 262, 216);
    chip(quick, 20, 18, 78, "灵感入口", GREEN, GREEN_BG);
    label(quick, 20, 61, 222, "一句话，安排好。", FONT_L, INK);
    label(quick, 20, 101, 222, "把想法变成任务提案，\n核对之后再加入清单。", FONT_S, MUTED);
    button(quick, 20, 160, 222, 38, "试试智能录入  >", true, go_assistant, NULL, "overview-assistant");
}

static void filter_clicked(lv_event_t * e)
{
    filter = (unsigned)(uintptr_t)lv_event_get_user_data(e);
    task_page = 0;
    dirty = true;
}

static void high_clicked(lv_event_t * e) { (void)e; high_only = !high_only; task_page = 0; dirty = true; }
static void paginate(lv_event_t * e)
{
    int delta = (int)(intptr_t)lv_event_get_user_data(e);
    if(delta < 0 && task_page) --task_page;
    if(delta > 0) ++task_page;
    dirty = true;
}

static void tasks(void)
{
    const ink_model_t * m = ink_model_get();
    unsigned pending = pending_count();
    char text[80];
    const unsigned counts[] = {m->count, pending, m->count - pending};
    const char * names[] = {"全部", "待完成", "已完成"};
    for(unsigned i = 0; i < 3; ++i) {
        snprintf(text, sizeof(text), "%s  %u", names[i], counts[i]);
        char control[30];
        snprintf(control, sizeof(control), "filter-%u", i);
        button(body, (int)i * 132, 0, 120, 42, text, filter == i, filter_clicked, (void *)(uintptr_t)i, control);
    }
    button(body, 568, 0, 208, 42, high_only ? "高优先级 · 已筛选" : "仅看高优先级", high_only, high_clicked, NULL, "filter-high");
    lv_obj_t * list = card(body, 0, 62, 776, 350);
    label(list, 58, 12, 360, "任务 / 点击标题编辑", FONT_S, MUTED);
    label(list, 531, 12, 80, "截止", FONT_S, MUTED);
    label(list, 630, 12, 100, "优先级", FONT_S, MUTED);
    rule(list, 16, 42, 744);
    unsigned indices[INK_TASK_CAPACITY], count = 0;
    for(unsigned i = 0; i < m->count; ++i) {
        if(filter == 1 && m->tasks[i].done) continue;
        if(filter == 2 && !m->tasks[i].done) continue;
        if(high_only && !m->tasks[i].high) continue;
        indices[count++] = i;
    }
    unsigned pages = count ? (count + 4) / 5 : 1;
    if(task_page >= pages) task_page = pages - 1;
    for(unsigned row = 0; row < 5; ++row) {
        unsigned index = task_page * 5 + row;
        if(index >= count) break;
        task_row(list, &m->tasks[indices[index]], 43 + (int)row * 51, 776, false);
        if(row < 4 && index + 1 < count) rule(list, 18, 94 + (int)row * 51, 740);
    }
    if(!count) {
        label(list, 270, 115, 250, "这里暂时没有任务", FONT_L, INK);
        label(list, 238, 160, 310, "换个筛选条件，或添加一件新任务。", FONT_S, MUTED);
    }
    rule(list, 16, 302, 744);
    snprintf(text, sizeof(text), "共 %u 条 · 本地容量 %u / 50", count, m->count);
    label(list, 20, 316, 380, text, FONT_S, MUTED);
    lv_obj_t * prev = button(list, 550, 309, 44, 34, "<", false, paginate, (void *)(intptr_t)-1, "page-prev");
    snprintf(text, sizeof(text), "%u / %u", task_page + 1, pages);
    label(list, 613, 316, 70, text, FONT_S, INK);
    lv_obj_t * next = button(list, 712, 309, 44, 34, ">", false, paginate, (void *)(intptr_t)1, "page-next");
    if(!task_page) lv_obj_add_state(prev, LV_STATE_DISABLED);
    if(task_page + 1 == pages) lv_obj_add_state(next, LV_STATE_DISABLED);
}

static void ai_changed(lv_event_t * e)
{
    snprintf(ai_text, sizeof(ai_text), "%s", lv_textarea_get_text(lv_event_get_target(e)));
}

static void example_clicked(lv_event_t * e)
{
    example_index = (unsigned)(uintptr_t)lv_event_get_user_data(e);
    snprintf(ai_text, sizeof(ai_text), "%s", ink_model_example(example_index));
    ink_model_cancel_proposal();
    dirty = true;
}

static void propose(lv_event_t * e)
{
    (void)e;
    ink_result_t result = ink_model_propose(ai_text, lv_tick_get());
    if(result != INK_OK) notify("当前为本地示例解析，请选择下方三条示例之一");
    if(keyboard) { lv_obj_del_async(keyboard); keyboard = NULL; }
    dirty = true;
}

static void confirm_proposal(lv_event_t * e)
{
    (void)e;
    ink_result_t result = ink_model_confirm(lv_tick_get());
    dirty = true;
    notify(result == INK_OK ? "提案已确认，任务清单与概览已联动更新" : ink_model_error(result));
}

static void cancel_proposal(lv_event_t * e)
{
    (void)e;
    ink_model_cancel_proposal();
    dirty = true;
}

static void assistant(void)
{
    const ink_proposal_t * proposal = &ink_model_get()->proposal;
    lv_obj_t * input = card(body, 0, 0, 370, 242);
    label(input, 20, 16, 330, "说说你想安排的事", FONT_L, INK);
    ai_input = textarea(input, 20, 62, 330, 98, ai_text);
    lv_obj_add_event_cb(ai_input, ai_changed, LV_EVENT_VALUE_CHANGED, NULL);
    bind_control("ai-input", ai_input);
    label(input, 20, 173, 330, "本地示例解析 · 尚未接入模型 API", FONT_S, MUTED);
    button(input, 20, 201, 104, 30, "键盘", false, show_keyboard, ai_input, "ai-keyboard");
    button(input, 136, 201, 214, 30, "生成任务提案  >", true, propose, NULL, "ai-propose");

    label(body, 0, 260, 360, "从一句简单的安排开始", FONT_S, MUTED);
    const char * short_examples[] = {"明天完成提案确认，设为高优先级", "今天检查字体，再整理接线记录", "本周完成电池独立供电测试"};
    for(unsigned i = 0; i < 3; ++i) {
        char control[32];
        snprintf(control, sizeof(control), "ai-example-%u", i);
        button(body, 0, 290 + (int)i * 43, 370, 36, short_examples[i], example_index == i, example_clicked, (void *)(uintptr_t)i, control);
    }

    lv_obj_t * result = card(body, 390, 0, 386, 412);
    chip(result, 22, 18, 112, proposal->confirmed ? "已加入清单" : proposal->valid ? "等待你确认" : "任务提案", proposal->confirmed ? GREEN : RED, proposal->confirmed ? GREEN_BG : RED_WASH);
    label(result, 22, 66, 340, proposal->confirmed ? "安排好了，开始吧。" : "核对后，再写入。", FONT_L, INK);
    label(result, 22, 109, 340, "自然语言写操作先生成提案，\n确认之前不会改变任务清单。", FONT_S, MUTED);
    if(proposal->valid || proposal->confirmed) {
        for(unsigned i = 0; i < proposal->count; ++i) {
            int y = 174 + (int)i * 68;
            chip(result, 22, y, 50, "新增", GREEN, GREEN_BG);
            single(result, 85, y, 278, proposal->items[i].title, FONT_M, INK);
            char detail[80];
            snprintf(detail, sizeof(detail), "%s · %s", ink_model_due(proposal->items[i].due), proposal->items[i].high ? "高优先级" : "普通优先级");
            label(result, 85, y + 31, 270, detail, FONT_S, MUTED);
        }
        if(example_index == 2) label(result, 22, 254, 340, "“本周”缺少具体日期，保留未设截止。", FONT_S, MUTED);
    }
    else {
        box(result, 22, 180, 342, 99, BG, 8);
        label(result, 42, 199, 302, "提案将在这里展开", FONT_M, INK);
        label(result, 42, 235, 302, "左侧选一句示例，点击生成即可预览。", FONT_S, MUTED);
    }
    rule(result, 22, 320, 342);
    if(proposal->valid) {
        label(result, 22, 335, 342, "10 分钟内有效 · 任务变化后需重新生成", FONT_S, MUTED);
        button(result, 22, 365, 108, 34, "取消", false, cancel_proposal, NULL, "ai-cancel");
        button(result, 142, 365, 222, 34, "确认加入任务", true, confirm_proposal, NULL, "ai-confirm");
    }
    else if(proposal->confirmed) {
        label(result, 22, 335, 340, "同一提案只写入一次。", FONT_S, GREEN);
        button(result, 22, 365, 342, 34, "查看任务清单  >", true, go_tasks, NULL, "ai-view-tasks");
    }
    else label(result, 22, 346, 342, "支持单项与多项示例 / 每次最多 2 项", FONT_S, MUTED);
}

static void select_frame(lv_event_t * e)
{
    show_last_frame = !show_last_frame;
    dirty = true;
}

static void paper_task(lv_obj_t * paper, const ink_task_t * task, int y)
{
    uint32_t color = task->high ? 0xB02C25 : 0x000000;
    lv_obj_t * mark = box(paper, 20, y + 5, 12, 12, WHITE, 1);
    lv_obj_set_style_border_color(mark, lv_color_hex(color), 0);
    lv_obj_set_style_border_width(mark, task->done ? 4 : 1, 0);
    single(paper, 44, y, 365, task->title, FONT_M, color);
    single(paper, 433, y + 2, 80, ink_model_due(task->due), FONT_S, color);
}

static void draw_paper(lv_obj_t * parent, const ink_frame_t * frame, bool empty)
{
    lv_obj_t * bezel = box(parent, 0, 50, 548, 337, INK, 11);
    lv_obj_t * paper = box(bezel, 10, 10, 528, 317, WHITE, 3);
    const ink_remote_status_t * remote = ink_remote_status();
    if(remote->enabled) {
        if(remote->has_frame) {
            lv_obj_t * img = lv_img_create(paper);
            lv_img_set_src(img, ink_remote_image());
            lv_obj_set_pos(img, 0, 0);
        }
        else {
            label(paper, 64, 110, 420, "等待后台的第一张画面", FONT_L, INK);
            label(paper, 46, 159, 440, "请启动后台，并检查 INK_BACKEND_URL 地址。", FONT_S, INK);
        }
        return;
    }
    if(empty) {
        label(paper, 94, 122, 350, "尚无本地已显示画面", FONT_L, 0x000000);
        label(paper, 84, 168, 370, "运行同步演示后，可在此检查缓存画面。", FONT_S, 0x000000);
        return;
    }
    int list_y = 68;
    unsigned count = frame->count;
    if(frame->layout == INK_PAPER_DASHBOARD) {
        unsigned top_modules = frame->modules & 7;
        unsigned columns = !!(top_modules & 1) + !!(top_modules & 2) + !!(top_modules & 4);
        int width = columns ? 488 / (int)columns : 488;
        unsigned col = 0;
        for(unsigned bit = 1; bit <= 4; bit <<= 1) {
            if(!(top_modules & bit)) continue;
            int x = 20 + (int)col++ * width;
            if(col > 1) box(paper, x - 10, 16, 1, 78, 0, 0);
            if(bit == INK_MODULE_DATE) {
                single(paper, x, 17, width - 15, date_short, FONT_M, 0);
                label(paper, x, 49, width - 15, weekday, FONT_M, 0);
                label(paper, x, 78, width - 15, "让计划留在桌面", FONT_S, 0);
            }
            else if(bit == INK_MODULE_WEATHER) {
                label(paper, x, 17, width - 15, "天气 / 所在地", FONT_M, 0);
                label(paper, x, 47, width - 15, "-- °C", FONT_XL, 0);
                label(paper, x, 81, width - 15, "天气数据未接入", FONT_S, 0);
            }
            else {
                label(paper, x, 17, width - 15, "室内环境", FONT_M, 0);
                label(paper, x, 49, width - 15, "-- °C / -- %", FONT_M, 0);
                label(paper, x, 81, width - 15, "传感器未接入", FONT_S, 0);
            }
        }
        int line_y = columns ? 112 : 22;
        box(paper, 20, line_y, 488, 1, 0, 0);
        label(paper, 20, line_y + 13, 290, "今日重点", FONT_L, 0);
        if(frame->modules & INK_MODULE_PROGRESS) {
            char progress[50];
            snprintf(progress, sizeof(progress), "已完成 %u / %u", frame->completed_tasks, frame->total_tasks);
            label(paper, 362, line_y + 20, 150, progress, FONT_S, 0);
        }
        list_y = line_y + 53;
        unsigned limit = columns ? 4 : 7;
        if(count > limit) count = limit;
    }
    else if(frame->layout == INK_PAPER_TASKS) {
        label(paper, 20, 14, 260, "今日 · 任务", FONT_L, 0);
        single(paper, 328, 18, 180, date_short, FONT_S, 0);
        box(paper, 20, 54, 488, 2, 0, 0);
        if(count > 6) count = 6;
    }
    else if(frame->layout == INK_PAPER_WEEK) {
        label(paper, 20, 15, 400, "未来一周 / 重要安排", FONT_L, 0);
        box(paper, 20, 56, 488, 2, 0, 0);
        const char * day_titles[] = {"今天", "明天", "稍后"};
        for(unsigned column = 0; column < 3; ++column) {
            int x = 20 + (int)column * 165;
            if(column) box(paper, x - 10, 74, 1, 178, 0, 0);
            label(paper, x, 74, 150, day_titles[column], FONT_L, column == 0 ? 0xB02C25 : 0);
            unsigned row = 0;
            for(unsigned i = 0; i < frame->count && row < 3; ++i) {
                int due = frame->items[i].due;
                if((column == 0 && due != 0) || (column == 1 && due != 1) || (column == 2 && due < 2)) continue;
                lv_obj_t * item = label(paper, x, 116 + (int)row++ * 48, 145, frame->items[i].title, FONT_S, frame->items[i].high ? 0xB02C25 : 0);
                lv_label_set_long_mode(item, LV_LABEL_LONG_DOT);
                lv_obj_set_height(item, 43);
            }
        }
        count = 0;
    }
    else {
        label(paper, 24, 22, 470, "给今天的一点提醒", FONT_XL, 0xB02C25);
        box(paper, 24, 76, 480, 2, 0, 0);
        label(paper, 24, 103, 470, "把重要的事，留在眼前。\n\n先核对，再确认；\n每一次有效同步，\n都让计划更清晰。", FONT_L, 0);
        count = 0;
    }
    for(unsigned i = 0; i < count; ++i) paper_task(paper, &frame->items[i], list_y + (int)i * 28);
    if(!frame->count && frame->layout <= INK_PAPER_TASKS)
        label(paper, 30, list_y + 10, 468, "任务已完成，享受片刻留白。", FONT_L, 0);
    box(paper, 20, 281, 488, 1, 0, 0);
    char status[100];
    snprintf(status, sizeof(status), "%s / %s", ink_model_paper_name(frame->layout), show_last_frame ? "本地缓存" : "目标预览");
    label(paper, 20, 290, 360, status, FONT_S, 0);
    single(paper, 407, 290, 101, "黑 / 白 / 红", FONT_S, 0);
}

static void layout_clicked(lv_event_t * e)
{
    unsigned layout = (unsigned)(uintptr_t)lv_event_get_user_data(e);
    if(ink_remote_status()->enabled) ink_remote_select(layout);
    else { ink_model_paper_layout(layout); show_last_frame = false; dirty = true; }
}

static void module_clicked(lv_event_t * e)
{
    unsigned flag = (unsigned)(uintptr_t)lv_event_get_user_data(e);
    ink_model_paper_module(flag, !(ink_model_get()->modules & flag));
    show_last_frame = false;
    dirty = true;
}

static void remote_refresh(lv_event_t * e)
{
    (void)e;
    ink_remote_refresh();
    notify("正在重新获取后台画面");
}

static void paper_page(void)
{
    const ink_model_t * m = ink_model_get();
    const ink_remote_status_t * remote = ink_remote_status();
    ink_frame_t target;
    ink_model_frame(&target);
    unsigned layout = remote->enabled ? remote->layout : m->paper_layout;
    for(unsigned i = 0; i < INK_PAPER_COUNT; ++i) {
        char name[32]; snprintf(name, sizeof(name), "paper-layout-%u", i);
        button(body, (int)i * 140, 0, 128, 36, ink_model_paper_name(i), layout == i, layout_clicked, (void *)(uintptr_t)i, name);
    }
    draw_paper(body, show_last_frame ? &m->displayed_frame : &target, show_last_frame && !m->has_displayed);
    label(body, 0, 394, 552, remote->enabled ? "后台画面 / 校验后替换 / 断网保留缓存" : "880 × 528 比例预览 / 模块可组合 / 版式可切换", FONT_S, MUTED);
    lv_obj_t * status = card(body, 566, 0, 210, 412);
    label(status, 18, 16, 174, remote->enabled ? "联网画面" : "展示设置", FONT_L, INK);
    if(remote->enabled) {
        chip(status, 18, 57, 174, remote->online ? "HTTP 后台已连接" : "离线 / 等待后台", remote->online ? GREEN : RED, remote->online ? GREEN_BG : RED_WASH);
        lv_obj_t * endpoint = label(status, 18, 100, 174, remote->endpoint, FONT_S, MUTED);
        lv_label_set_long_mode(endpoint, LV_LABEL_LONG_DOT); lv_obj_set_height(endpoint, 47);
        char version[80]; snprintf(version, sizeof(version), "后台画面版本 v%u", remote->version);
        label(status, 18, 157, 174, version, FONT_M, INK);
        label(status, 18, 196, 174, "模块、任务与文字\n请在浏览器后台设计。", FONT_S, MUTED);
        button(status, 18, 265, 174, 40, "重新获取后台", true, remote_refresh, NULL, "paper-remote-refresh");
        label(status, 18, 322, 174, remote->error, FONT_S, MUTED);
        label(status, 18, 372, 174, "实体墨水屏尚未接入", FONT_S, MUTED);
    }
    else {
        label(status, 18, 57, 174, "综合看板模块", FONT_S, MUTED);
        const char * modules[] = {"日期", "天气", "室内环境", "任务进度"};
        for(unsigned i = 0; i < 4; ++i) {
            char text[64], name[32];
            snprintf(text, sizeof(text), "%s  %s", m->modules & (1U << i) ? "已开" : "已关", modules[i]);
            snprintf(name, sizeof(name), "paper-module-%u", i);
            button(status, 18, 87 + (int)i * 34, 174, 28, text, false, module_clicked, (void *)(uintptr_t)(1U << i), name);
        }
        const char * phases[] = {"等待演示同步", "操作已保存", "终端已下载", "显示处理中", "演示已显示"};
        label(status, 18, 239, 174, phases[m->sync_stage], FONT_M, INK);
        label(status, 18, 275, 174, "天气与传感器均未接入", FONT_S, MUTED);
        button(status, 18, 311, 174, 38, "运行同步演示", true, sync_clicked, NULL, "paper-sync");
        button(status, 18, 362, 174, 32, show_last_frame ? "查看目标画面" : "查看已显示画面", false, select_frame, NULL, "paper-frame-toggle");
    }
}

static void offline_clicked(lv_event_t * e)
{
    (void)e;
    ink_model_offline(!ink_model_get()->offline);
    dirty = true;
    notify(ink_model_get()->offline ? "已模拟离线，最后有效画面继续保留" : "已恢复本地演示，可重新运行同步");
}

static void options_changed(lv_event_t * e)
{
    unsigned which = (unsigned)(uintptr_t)lv_event_get_user_data(e);
    bool value = lv_obj_has_state(lv_event_get_target(e), LV_STATE_CHECKED);
    const ink_model_t * m = ink_model_get();
    ink_model_display_options(which == 0 ? value : m->pending_only, which == 1 ? value : m->skip_unchanged);
    dirty = true;
}

static void option_switch(lv_obj_t * parent, int y, const char * title, const char * detail, bool checked, unsigned which)
{
    label(parent, 20, y, 250, title, FONT_M, INK);
    label(parent, 20, y + 30, 255, detail, FONT_S, MUTED);
    lv_obj_t * sw = lv_switch_create(parent);
    lv_obj_set_pos(sw, 306, y + 5);
    lv_obj_set_size(sw, 48, 26);
    lv_obj_set_style_anim_time(sw, 0, 0);
    lv_obj_set_style_transition(sw, &no_transition, LV_PART_INDICATOR | LV_STATE_CHECKED);
    lv_obj_set_style_bg_color(sw, lv_color_hex(GREEN), LV_PART_INDICATOR | LV_STATE_CHECKED);
    if(checked) lv_obj_add_state(sw, LV_STATE_CHECKED);
    lv_obj_add_event_cb(sw, options_changed, LV_EVENT_VALUE_CHANGED, (void *)(uintptr_t)which);
    bind_control(which ? "option-dedup" : "option-pending", sw);
}

static void device(void)
{
    const ink_model_t * m = ink_model_get();
    lv_obj_t * connections = card(body, 0, 0, 382, 222);
    label(connections, 20, 16, 340, "连接状态", FONT_L, INK);
    const char * names[] = {"统一任务后端", "MQTT 消息服务", "ESP32-S3 终端"};
    const char * protocols[] = {"HTTP / 任务与位图快照", "通知与设备状态回执", "SPI / 三色电子纸"};
    for(unsigned i = 0; i < 3; ++i) {
        int y = 64 + (int)i * 50;
        label(connections, 20, y, 235, names[i], FONT_M, INK);
        label(connections, 20, y + 25, 270, protocols[i], FONT_S, MUTED);
        bool connected = i == 0 && ink_remote_status()->online;
        chip(connections, 291, y + 3, 70, connected ? "已连接" : "未接入", connected ? GREEN : MUTED, connected ? GREEN_BG : BG);
    }
    lv_obj_t * options = card(body, 402, 0, 374, 222);
    label(options, 20, 16, 334, "本地演示画面偏好", FONT_L, INK);
    option_switch(options, 69, "仅显示待完成任务", "完成的事项不占用墨水屏空间", m->pending_only, 0);
    rule(options, 20, 137, 334);
    option_switch(options, 155, "相同画面跳过刷新", "按可见内容判断，减少重复刷新", m->skip_unchanged, 1);

    lv_obj_t * hardware = card(body, 0, 242, 382, 170);
    label(hardware, 20, 16, 340, "拟用屏幕 / 待实物核验", FONT_M, INK);
    label(hardware, 20, 58, 342, "880 × 528   /   黑白红三色\nHINK-E075A07-A0 · 全刷方案", FONT_M, MUTED);
    label(hardware, 20, 127, 342, "刷新时长与供电能力均以实物测试为准。", FONT_S, MUTED);

    lv_obj_t * simulation = card(body, 402, 242, 374, 170);
    label(simulation, 20, 16, 334, "离线与缓存演示", FONT_M, INK);
    char text[100];
    snprintf(text, sizeof(text), "任务版本 v%u · 模拟刷新 %u 次", m->version, m->refresh_count);
    label(simulation, 20, 52, 334, text, FONT_S, MUTED);
    label(simulation, 20, 80, 334, "模拟离线会保留最后一次有效显示画面。", FONT_S, MUTED);
    button(simulation, 20, 117, 158, 36, m->offline ? "恢复演示连接" : "模拟终端离线", false, offline_clicked, NULL, "device-offline");
    button(simulation, 190, 117, 164, 36, "运行同步演示", true, sync_clicked, NULL, "device-sync");
}

static void refresh_body(void)
{
    /* Keep navigation controls; drop references to widgets from the previous body/modal. */
    control_count = INK_PAGE_COUNT;
    ai_input = NULL;
    lv_obj_clean(stage);
    label(stage, 0, 26, 590, "M O X U   /   个人桌面任务终端", FONT_S, MUTED);
    label(stage, 0, 56, 530, titles[page], FONT_XL, INK);
    label(stage, 0, 96, 615, subtitles[page], FONT_S, MUTED);
    chip(stage, 662, 29, 114, page == INK_PAGE_PAPER && ink_remote_status()->enabled ? "联网预览" : "本地演示", RED, RED_WASH);
    if(page == INK_PAGE_TASKS) button(stage, 638, 66, 138, 40, "+ 新建任务", true, open_editor, NULL, "task-new");
    else single(stage, 618, 74, 158, weekday, FONT_M, MUTED);
    body = box(stage, 0, 138, 776, 412, BG, 0);
    for(unsigned i = 0; i < INK_PAGE_COUNT; ++i) {
        lv_obj_set_style_bg_opa(nav[i], i == page ? LV_OPA_COVER : LV_OPA_TRANSP, 0);
        lv_obj_set_style_bg_color(nav[i], lv_color_hex(INK), 0);
        for(unsigned j = 0; j < lv_obj_get_child_cnt(nav[i]); ++j)
            lv_obj_set_style_text_color(lv_obj_get_child(nav[i], j), lv_color_hex(i == page ? WHITE : MUTED), 0);
    }
    switch(page) {
        case INK_PAGE_OVERVIEW: overview(); break;
        case INK_PAGE_TASKS: tasks(); break;
        case INK_PAGE_ASSISTANT: assistant(); break;
        case INK_PAGE_PAPER: paper_page(); break;
        case INK_PAGE_DEVICE: device(); break;
        default: break;
    }
    dirty = false;
}

void ink_app_refresh(void)
{
    if(dirty && !overlay) {
        if(keyboard) { lv_obj_del(keyboard); keyboard = NULL; }
        refresh_body();
    }
}

static void ui_tick(lv_timer_t * timer)
{
    (void)timer;
    if(ink_model_tick(lv_tick_get())) dirty = true;
    if(ink_remote_poll()) {
        dirty = true;
        lv_label_set_text(source_footer, "后台画面经 HTTP 获取 · 其它页为本地示例 · 实体屏未接入");
    }
    ink_app_refresh();
}

void ink_app_show(ink_page_t selected)
{
    if(selected >= INK_PAGE_COUNT || overlay) return;
    page = selected;
    dirty = true;
}

ink_page_t ink_app_page(void) { return page; }
lv_obj_t * ink_app_textarea(void) { return editor_title ? editor_title : ai_input; }

void ink_app_init(void)
{
    ink_model_init();
    ink_remote_init();
    lv_disp_t * display = lv_disp_get_default();
    lv_theme_t * theme = lv_theme_default_init(display, lv_color_hex(GREEN), lv_color_hex(RED), false, FONT_M);
    lv_disp_set_theme(display, theme);
    time_t now = time(NULL);
    struct tm local;
    localtime_r(&now, &local);
    const char * days[] = {"星期日", "星期一", "星期二", "星期三", "星期四", "星期五", "星期六"};
    snprintf(date_text, sizeof(date_text), "%04d 年 %02d 月 %02d 日", local.tm_year + 1900, local.tm_mon + 1, local.tm_mday);
    snprintf(date_short, sizeof(date_short), "%04d.%02d.%02d", local.tm_year + 1900, local.tm_mon + 1, local.tm_mday);
    snprintf(weekday, sizeof(weekday), "%s / %02d.%02d", days[local.tm_wday], local.tm_mon + 1, local.tm_mday);
    snprintf(ai_text, sizeof(ai_text), "%s", ink_model_example(0));
    root = lv_scr_act();
    lv_obj_set_style_bg_color(root, lv_color_hex(BG), 0);
    lv_obj_clear_flag(root, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_t * side = box(root, 0, 0, 184, 600, SIDEBAR, 0);
    lv_obj_t * logo = box(side, 22, 30, 36, 36, INK, 9);
    box(logo, 8, 10, 18, 2, WHITE, 0);
    box(logo, 8, 17, 13, 2, WHITE, 0);
    box(logo, 8, 24, 8, 2, WHITE, 0);
    box(logo, 26, 5, 5, 5, RED, 3);
    label(side, 70, 23, 100, "墨序", FONT_XL, INK);
    label(side, 24, 81, 142, "I N K   D E S K", FONT_S, MUTED);
    label(side, 24, 122, 144, "工作空间", FONT_S, MUTED);
    for(unsigned i = 0; i < INK_PAGE_COUNT; ++i) {
        char name[24];
        snprintf(name, sizeof(name), "nav-%u", i);
        nav[i] = button(side, 12, 158 + (int)i * 54, 160, 46, "", false, navigate, (void *)(uintptr_t)i, name);
        label(nav[i], 16, 13, 24, nav_symbols[i], &lv_font_montserrat_20, MUTED);
        label(nav[i], 47, 11, 108, titles[i], FONT_M, MUTED);
    }
    lv_obj_t * badge = box(side, 16, 474, 152, 84, 0xE2E4DA, 9);
    label(badge, 14, 12, 130, "ESP32-S3", &lv_font_montserrat_14, INK);
    box(badge, 14, 45, 6, 6, RED, 3);
    label(badge, 28, 38, 115, "实体设备待接入", FONT_S, MUTED);
    label(side, 24, 573, 145, "毕业设计 / 交互原型", FONT_S, MUTED);
    rule(root, 216, 570, 776);
    source_footer = label(root, 216, 579, 600, ink_remote_status()->enabled ? "后台画面经 HTTP 获取 · 其它页为本地示例 · 实体屏未接入" : "本地演示数据 · 本次运行有效 · 后端与实体设备未连接", FONT_S, MUTED);
    label(root, 836, 579, 156, "LVGL 8.2 / 1024×600", FONT_S, MUTED);
    stage = box(root, 216, 0, 776, 550, BG, 0);
    page = ink_remote_status()->enabled ? INK_PAGE_PAPER : INK_PAGE_OVERVIEW;
    dirty = true;
    ink_app_refresh();
    lv_timer_create(ui_tick, 40, NULL);
}
