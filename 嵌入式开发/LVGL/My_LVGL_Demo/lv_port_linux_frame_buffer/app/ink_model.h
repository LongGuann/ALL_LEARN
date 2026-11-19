#ifndef INK_MODEL_H
#define INK_MODEL_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#define INK_TASK_CAPACITY 50
#define INK_TITLE_BYTES 241 /* 80 UTF-8 Chinese characters. */
#define INK_FRAME_TASKS 8
#define INK_PROPOSAL_ITEMS 2

typedef struct {
    uint32_t id;
    char title[INK_TITLE_BYTES];
    int due; /* Relative to the demo reference day; 99 means no deadline. */
    bool high;
    bool done;
} ink_task_t;

typedef enum {
    INK_OK, INK_INVALID, INK_FULL, INK_NOT_FOUND, INK_CONFLICT,
    INK_EXPIRED, INK_ALREADY_CONFIRMED, INK_OFFLINE, INK_UNCHANGED
} ink_result_t;

typedef struct {
    ink_task_t items[INK_PROPOSAL_ITEMS];
    unsigned count;
    uint32_t version;
    uint32_t created_ms;
    bool valid;
    bool confirmed;
} ink_proposal_t;

typedef enum {
    INK_SYNC_IDLE, INK_SYNC_SAVED, INK_SYNC_DOWNLOADED,
    INK_SYNC_REFRESHING, INK_SYNC_DONE
} ink_sync_stage_t;

typedef enum { INK_PAPER_DASHBOARD, INK_PAPER_TASKS, INK_PAPER_WEEK, INK_PAPER_NOTE, INK_PAPER_COUNT } ink_paper_layout_t;
enum { INK_MODULE_DATE = 1, INK_MODULE_WEATHER = 2, INK_MODULE_ENVIRONMENT = 4, INK_MODULE_PROGRESS = 8 };

typedef struct {
    ink_task_t items[INK_FRAME_TASKS];
    unsigned count;
    uint32_t version;
    uint32_t hash;
    ink_paper_layout_t layout;
    unsigned modules;
    unsigned total_tasks, completed_tasks;
} ink_frame_t;

typedef struct {
    ink_task_t tasks[INK_TASK_CAPACITY];
    unsigned count;
    uint32_t next_id;
    uint32_t version;
    ink_proposal_t proposal;
    ink_frame_t active_frame;
    ink_frame_t displayed_frame;
    ink_sync_stage_t sync_stage;
    uint32_t phase_ms;
    unsigned refresh_count;
    bool offline;
    bool pending_only;
    bool skip_unchanged;
    bool queued;
    bool has_displayed;
    char last_sync[24];
    ink_paper_layout_t paper_layout;
    unsigned modules;
} ink_model_t;

void ink_model_init(void);
const ink_model_t * ink_model_get(void);
const ink_task_t * ink_model_task(uint32_t id);
ink_result_t ink_model_add(const char * title, int due, bool high);
ink_result_t ink_model_edit(uint32_t id, const char * title, int due, bool high);
ink_result_t ink_model_toggle(uint32_t id);
ink_result_t ink_model_delete(uint32_t id);
/* The three fixed examples are a local demo adapter, not an LLM request. */
const char * ink_model_example(unsigned index);
ink_result_t ink_model_propose(const char * text, uint32_t now_ms);
ink_result_t ink_model_confirm(uint32_t now_ms);
void ink_model_cancel_proposal(void);
void ink_model_frame(ink_frame_t * out);
ink_result_t ink_model_sync(uint32_t now_ms);
bool ink_model_tick(uint32_t now_ms);
void ink_model_offline(bool offline);
void ink_model_display_options(bool pending_only, bool skip_unchanged);
void ink_model_paper_layout(ink_paper_layout_t layout);
void ink_model_paper_module(unsigned flag, bool enabled);
const char * ink_model_paper_name(ink_paper_layout_t layout);
const char * ink_model_due(int due);
const char * ink_model_error(ink_result_t result);

#endif
