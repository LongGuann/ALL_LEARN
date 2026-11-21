#include "ink_model.h"
#include <stdio.h>
#include <string.h>
#include <time.h>

static ink_model_t model;
static const char * examples[] = {
    "明天完成自然语言提案确认，设为高优先级。",
    "今天检查中文字体，再整理屏幕接线记录。",
    "本周完成电池独立供电测试。"
};

static bool title_valid(const char * title)
{
    if(!title || !*title || strlen(title) >= INK_TITLE_BYTES) return false;
    unsigned count = 0;
    bool visible = false;
    const unsigned char * p = (const unsigned char *)title;
    while(*p) {
        uint32_t code;
        unsigned n;
        if(*p < 0x80) { code = *p; n = 1; }
        else if(*p >= 0xc2 && *p <= 0xdf) { code = *p & 0x1f; n = 2; }
        else if(*p >= 0xe0 && *p <= 0xef) { code = *p & 0x0f; n = 3; }
        else if(*p >= 0xf0 && *p <= 0xf4) { code = *p & 0x07; n = 4; }
        else return false;
        for(unsigned i = 1; i < n; ++i) {
            if((p[i] & 0xc0) != 0x80) return false;
            code = (code << 6) | (p[i] & 0x3f);
        }
        if((n == 3 && code < 0x800) || (n == 4 && code < 0x10000) ||
           code > 0x10ffff || (code >= 0xd800 && code <= 0xdfff) || code < 32) return false;
        if(code != ' ' && code != 0x3000) visible = true;
        if(++count > 80) return false;
        p += n;
    }
    return visible;
}

static bool due_valid(int due)
{
    return due == -1 || due == 0 || due == 1 || due == 7 || due == 99;
}

static ink_task_t * find_task(uint32_t id)
{
    for(unsigned i = 0; i < model.count; ++i)
        if(model.tasks[i].id == id) return &model.tasks[i];
    return NULL;
}

static void changed(void)
{
    ++model.version;
    if(model.sync_stage >= INK_SYNC_SAVED && model.sync_stage <= INK_SYNC_REFRESHING)
        model.queued = true;
}

void ink_model_init(void)
{
    memset(&model, 0, sizeof(model));
    model.next_id = 1;
    model.pending_only = true;
    model.skip_unchanged = true;
    model.modules = INK_MODULE_DATE | INK_MODULE_WEATHER | INK_MODULE_ENVIRONMENT | INK_MODULE_PROGRESS;
    ink_model_add("完成墨水屏黑红双色点屏", 0, true);
    ink_model_add("整理 MQTT 消息与回执字段", 0, false);
    ink_model_add("核对中文任务的字号与排版", 0, false);
    ink_model_add("实现自然语言提案确认", 1, true);
    ink_model_add("梳理三入口任务同步流程", 0, false);
    ink_model_add("记录开发板与屏幕接线", -1, false);
    model.tasks[4].done = true;
    model.tasks[5].done = true;
    model.version = 1;
}

const ink_model_t * ink_model_get(void) { return &model; }
const ink_task_t * ink_model_task(uint32_t id) { return find_task(id); }

ink_result_t ink_model_add(const char * title, int due, bool high)
{
    if(!title_valid(title) || !due_valid(due)) return INK_INVALID;
    if(model.count == INK_TASK_CAPACITY) return INK_FULL;
    ink_task_t * task = &model.tasks[model.count++];
    memset(task, 0, sizeof(*task));
    task->id = model.next_id++;
    snprintf(task->title, sizeof(task->title), "%s", title);
    task->due = due;
    task->high = high;
    changed();
    return INK_OK;
}

ink_result_t ink_model_edit(uint32_t id, const char * title, int due, bool high)
{
    if(!title_valid(title) || !due_valid(due)) return INK_INVALID;
    ink_task_t * task = find_task(id);
    if(!task) return INK_NOT_FOUND;
    if(!strcmp(task->title, title) && task->due == due && task->high == high) return INK_UNCHANGED;
    snprintf(task->title, sizeof(task->title), "%s", title);
    task->due = due;
    task->high = high;
    changed();
    return INK_OK;
}

ink_result_t ink_model_toggle(uint32_t id)
{
    ink_task_t * task = find_task(id);
    if(!task) return INK_NOT_FOUND;
    task->done = !task->done;
    changed();
    return INK_OK;
}

ink_result_t ink_model_delete(uint32_t id)
{
    for(unsigned i = 0; i < model.count; ++i) {
        if(model.tasks[i].id != id) continue;
        memmove(&model.tasks[i], &model.tasks[i + 1], (model.count - i - 1) * sizeof(ink_task_t));
        --model.count;
        changed();
        return INK_OK;
    }
    return INK_NOT_FOUND;
}

const char * ink_model_example(unsigned index) { return examples[index % 3]; }

ink_result_t ink_model_propose(const char * text, uint32_t now_ms)
{
    unsigned example;
    for(example = 0; example < 3; ++example) if(text && !strcmp(text, examples[example])) break;
    if(example == 3) return INK_INVALID;
    ink_proposal_t * p = &model.proposal;
    memset(p, 0, sizeof(*p));
    p->count = example == 1 ? 2 : 1;
    p->version = model.version;
    p->created_ms = now_ms;
    p->valid = true;
    const char * titles[3][2] = {
        {"完成自然语言提案确认", NULL},
        {"检查中文字体", "整理屏幕接线记录"},
        {"完成电池独立供电测试", NULL}
    };
    for(unsigned i = 0; i < p->count; ++i) {
        snprintf(p->items[i].title, INK_TITLE_BYTES, "%s", titles[example][i]);
        /* "本周" has no exact date: leave its deadline unset. */
        p->items[i].due = example == 0 ? 1 : example == 1 ? 0 : 99;
        p->items[i].high = example == 0;
    }
    return INK_OK;
}

ink_result_t ink_model_confirm(uint32_t now_ms)
{
    ink_proposal_t * p = &model.proposal;
    if(p->confirmed) return INK_ALREADY_CONFIRMED;
    if(!p->valid) return INK_INVALID;
    if((uint32_t)(now_ms - p->created_ms) >= 600000U) { p->valid = false; return INK_EXPIRED; }
    if(p->version != model.version) { p->valid = false; return INK_CONFLICT; }
    if(model.count + p->count > INK_TASK_CAPACITY) return INK_FULL;
    /* Preflight all items before the batch write; no partially applied proposal. */
    for(unsigned i = 0; i < p->count; ++i)
        if(!title_valid(p->items[i].title) || !due_valid(p->items[i].due)) return INK_INVALID;
    for(unsigned i = 0; i < p->count; ++i) {
        ink_task_t task = p->items[i];
        task.id = model.next_id++;
        model.tasks[model.count++] = task;
    }
    changed();
    p->valid = false;
    p->confirmed = true;
    return INK_OK;
}

void ink_model_cancel_proposal(void) { memset(&model.proposal, 0, sizeof(model.proposal)); }

static uint32_t hash_bytes(uint32_t hash, const void * data, size_t size)
{
    const unsigned char * p = data;
    while(size--) hash = (hash ^ *p++) * 16777619U;
    return hash;
}

void ink_model_frame(ink_frame_t * out)
{
    memset(out, 0, sizeof(*out));
    out->version = model.version;
    out->hash = 2166136261U;
    out->layout = model.paper_layout;
    out->modules = model.modules;
    out->total_tasks = model.count;
    for(unsigned i = 0; i < model.count; ++i) out->completed_tasks += model.tasks[i].done;
    out->hash = hash_bytes(out->hash, &out->layout, sizeof(out->layout));
    out->hash = hash_bytes(out->hash, &out->modules, sizeof(out->modules));
    if(out->modules & INK_MODULE_PROGRESS) {
        out->hash = hash_bytes(out->hash, &out->total_tasks, sizeof(out->total_tasks));
        out->hash = hash_bytes(out->hash, &out->completed_tasks, sizeof(out->completed_tasks));
    }
    /* High-priority tasks first, preserving creation order within each group. */
    for(int priority = 1; priority >= 0; --priority) {
        for(unsigned i = 0; i < model.count && out->count < INK_FRAME_TASKS; ++i) {
            const ink_task_t * task = &model.tasks[i];
            if(task->high != (bool)priority || (model.pending_only && task->done)) continue;
            out->items[out->count++] = *task;
            out->hash = hash_bytes(out->hash, task->title, strlen(task->title));
            const unsigned char fields[] = {(unsigned char)(task->due + 1), task->high, task->done};
            out->hash = hash_bytes(out->hash, fields, sizeof(fields));
        }
    }
}

ink_result_t ink_model_sync(uint32_t now_ms)
{
    if(model.offline) return INK_OFFLINE;
    if(model.sync_stage >= INK_SYNC_SAVED && model.sync_stage <= INK_SYNC_REFRESHING) {
        model.queued = true;
        return INK_OK;
    }
    ink_model_frame(&model.active_frame);
    if(model.has_displayed && model.skip_unchanged && model.active_frame.hash == model.displayed_frame.hash) {
        model.displayed_frame.version = model.version;
        return INK_UNCHANGED;
    }
    model.phase_ms = now_ms;
    model.sync_stage = INK_SYNC_SAVED;
    model.queued = false;
    return INK_OK;
}

bool ink_model_tick(uint32_t now_ms)
{
    if(model.offline || model.sync_stage < INK_SYNC_SAVED || model.sync_stage > INK_SYNC_REFRESHING)
        return false;
    if((uint32_t)(now_ms - model.phase_ms) < 800) return false;
    model.phase_ms = now_ms;
    model.sync_stage++;
    if(model.sync_stage == INK_SYNC_DONE) {
        model.displayed_frame = model.active_frame;
        model.has_displayed = true;
        ++model.refresh_count;
        time_t now = time(NULL);
        struct tm local;
        localtime_r(&now, &local);
        strftime(model.last_sync, sizeof(model.last_sync), "%H:%M", &local);
        if(model.queued) {
            model.queued = false;
            ink_model_sync(now_ms);
        }
    }
    return true;
}

void ink_model_offline(bool offline)
{
    model.offline = offline;
    if(offline) {
        model.sync_stage = model.has_displayed ? INK_SYNC_DONE : INK_SYNC_IDLE;
        model.queued = false;
    }
}

void ink_model_display_options(bool pending_only, bool skip_unchanged)
{
    model.pending_only = pending_only;
    model.skip_unchanged = skip_unchanged;
    if(model.sync_stage >= INK_SYNC_SAVED && model.sync_stage <= INK_SYNC_REFRESHING) model.queued = true;
}

void ink_model_paper_layout(ink_paper_layout_t layout)
{
    if(layout >= INK_PAPER_COUNT || layout == model.paper_layout) return;
    model.paper_layout = layout;
    changed();
}

void ink_model_paper_module(unsigned flag, bool enabled)
{
    unsigned next = enabled ? model.modules | flag : model.modules & ~flag;
    if(next != model.modules) { model.modules = next; changed(); }
}

const char * ink_model_paper_name(ink_paper_layout_t layout)
{
    static const char * names[] = {"综合看板", "任务清单", "一周安排", "便签公告"};
    return layout < INK_PAPER_COUNT ? names[layout] : names[0];
}

const char * ink_model_due(int due)
{
    switch(due) {
        case -1: return "昨天";
        case 0: return "今天";
        case 1: return "明天";
        case 7: return "一周后";
        default: return "未设截止";
    }
}

const char * ink_model_error(ink_result_t result)
{
    switch(result) {
        case INK_OK: return "已保存到本地演示任务";
        case INK_FULL: return "本地任务已达 50 条，请先删除部分任务";
        case INK_NOT_FOUND: return "任务已不存在，请重新查看";
        case INK_CONFLICT: return "任务已有变化，请重新生成提案";
        case INK_EXPIRED: return "提案已超过 10 分钟，请重新生成";
        case INK_ALREADY_CONFIRMED: return "这份提案已确认，无需重复提交";
        case INK_OFFLINE: return "当前为模拟离线，请先恢复演示连接";
        case INK_UNCHANGED: return "画面内容未变化，已跳过模拟刷新";
        default: return "请填写 1–80 字的有效任务标题";
    }
}
