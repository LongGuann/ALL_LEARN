/**
 * @file    ui_manager.c
 * @brief   跨线程安全 UI 事件环形队列与 Toast 提示条实现
 * @details 采用互斥锁保护的定长环形队列承接后台网络/采集线程事件，主线程每 30ms
 *          限流消费（单帧上限 8 条），兼顾界面响应实时性与渲染帧率稳定性。
 */
#include "ui_manager.h"

#include <bits/pthreadtypes.h>
#include <pthread.h>
#include <stdbool.h>
#include <string.h>

#include "log.h"
#include "lvgl.h"
#include "storage/font_loader.h"
#include "ui_anim.h"
#include "ui_theme.h"

/* 环形事件队列最大容量（单位：条） */
#define UI_EVENT_QUEUE_CAP 32

/* 跨线程事件环形队列及主线程轮询状态变量 */
static ui_event_t         g_ui_q[UI_EVENT_QUEUE_CAP];          /* g_ui_q: 定长事件环形缓冲区 */
static int                g_q_head    = 0;                     /* g_q_head: 队头读取索引（0 ~ UI_EVENT_QUEUE_CAP-1） */
static int                g_q_tail    = 0;                     /* g_q_tail: 队尾写入索引（0 ~ UI_EVENT_QUEUE_CAP-1） */
static int                g_q_count   = 0;                     /* g_q_count: 当前队列内积压事件数量 */
static pthread_mutex_t    g_ui_mutex  = PTHREAD_MUTEX_INITIALIZER; /* g_ui_mutex: 保护环形队列读写指针与计数的互斥锁 */
static ui_event_handler_t g_handler   = NULL;                  /* g_handler: 主线程事件消费回调函数指针 */
static lv_timer_t        *g_poll_tmr  = NULL;                  /* g_poll_tmr: LVGL 30ms 事件轮询定时器句柄 */

/**
 * @brief  后台线程安全投递 UI 事件至环形队列尾部
 * @param  ev  待入队的事件结构体指针
 * @return 0 入队成功；-1 参数为空或队列满导致事件丢弃
 */
int ui_post_event(const ui_event_t *ev)
{
    if(!ev) return -1;
    pthread_mutex_lock(&g_ui_mutex);
    if(g_q_count >= UI_EVENT_QUEUE_CAP) {
        LOG_W("[UI Queue] 事件队列已满, 丢弃事件 type = %d ", ev->type);
        pthread_mutex_unlock(&g_ui_mutex);
        return -1;
    }
    g_ui_q[g_q_tail] = *ev;
    g_q_tail = (g_q_tail + 1) % UI_EVENT_QUEUE_CAP;
    g_q_count++;
    pthread_mutex_unlock(&g_ui_mutex);
    return 0;
}

/**
 * @brief  主线程安全从环形队列头部弹出一条 UI 事件
 * @param  out  用于接收出队事件的目标结构体指针
 * @return true 成功取出事件；false 参数为空或当前队列为空
 */
bool ui_pop_event(ui_event_t *out)
{
    if(!out) return false;
    pthread_mutex_lock(&g_ui_mutex);
    if(g_q_count == 0) {
        pthread_mutex_unlock(&g_ui_mutex);
        return false;
    }
    *out = g_ui_q[g_q_head];
    g_q_head = (g_q_head + 1) % UI_EVENT_QUEUE_CAP;
    g_q_count--;
    pthread_mutex_unlock(&g_ui_mutex);
    return true;
}

/**
 * @brief  LVGL 主线程周期轮询回调，批量消费队列中的待处理事件
 * @param  tmr  触发本次回调的 LVGL 定时器对象指针
 */
static void ui_poll_timer_cb(lv_timer_t *tmr)
{
    (void)tmr;
    ui_event_t ev;        /* ev: 单次出队的临时事件副本 */
    int processed = 0;    /* processed: 本次定时回调已处理的事件计数 */

    /* 单帧最多处理 8 条，避免瞬时消息洪峰阻塞主线程动画与触控响应 */
    while (processed < 8 && ui_pop_event(&ev)) {
        if (g_handler) {
            g_handler(&ev);
        }
        processed++;
    }
}

/**
 * @brief  重置事件队列状态并创建 30ms 主线程轮询定时器
 * @param  handler  主线程事件处理回调
 */
void ui_manager_init(ui_event_handler_t handler)
{
    pthread_mutex_lock(&g_ui_mutex);
    g_q_head  = 0;
    g_q_tail  = 0;
    g_q_count = 0;
    g_handler = handler;
    pthread_mutex_unlock(&g_ui_mutex);

    if (!g_poll_tmr) {
        g_poll_tmr = lv_timer_create(ui_poll_timer_cb, 30, NULL);
    }
    LOG_I("[UI Manager] 跨线程安全 UI 事件桥梁已启动 (30ms 轮询)");
}

/**
 * @brief  停止轮询定时器并注销事件处理回调
 */
void ui_manager_deinit(void)
{
    if (g_poll_tmr) {
        lv_timer_delete(g_poll_tmr);
        g_poll_tmr = NULL;
    }
    g_handler = NULL;
}

/**
 * @brief  在顶层画布底部居中弹出带浮入/淡出动画的悬浮提示条（停留 2.2 秒后自动销毁）
 * @param  msg       待展示的提示文本
 * @param  is_error  是否为错误警示配色
 */
void ui_show_toast(const char *msg, bool is_error)
{
    if (!msg || msg[0] == '\0') {
        return;
    }
    lv_obj_t *layer = lv_layer_top(); /* layer: LVGL 顶层覆盖层，确保提示不被常规页面遮挡 */
    lv_obj_t *toast = lv_obj_create(layer); /* toast: 提示条背景容器 */
    lv_obj_set_size(toast, LV_SIZE_CONTENT, LV_SIZE_CONTENT);
    lv_obj_set_style_max_width(toast, 520, 0);
    lv_obj_set_style_bg_color(toast, is_error ? lv_color_hex(0xB91C1C) : ui_theme_primary_color(), 0);
    lv_obj_set_style_bg_opa(toast, LV_OPA_90, 0);
    lv_obj_set_style_border_width(toast, 0, 0);
    lv_obj_set_style_radius(toast, 12, 0);
    lv_obj_set_style_pad_hor(toast, 20, 0);
    lv_obj_set_style_pad_ver(toast, 10, 0);
    lv_obj_align(toast, LV_ALIGN_BOTTOM_MID, 0, -32);
    lv_obj_set_scrollable(toast, false);

    lv_obj_t *lbl = lv_label_create(toast); /* lbl: 提示条正文标签 */
    lv_label_set_text(lbl, msg);
    lv_obj_set_style_text_font(lbl, font_zh_16(), 0);
    lv_obj_set_style_text_color(lbl, lv_color_hex(0xFFFFFF), 0);

    ui_anim_toast_lifecycle(toast, 2200);
}
