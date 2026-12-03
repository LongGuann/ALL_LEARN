/**
 * @file    view_chat.h
 * @brief   双栏即时通讯与 AI 对话视图模块接口
 * @details 左侧提供置顶会话（AI 助手、公共聊天室）及动态在线好友列表，右侧提供
 *          防 OOM 限额气泡滚动流、软键盘联动输入栏与五子棋对局邀请入口。
 */
#ifndef __VIEW_CHAT_H__
#define __VIEW_CHAT_H__

#include <stdbool.h>
#include "app_ui.h"
#include "lvgl.h"

/* 单会话气泡控件最大保留数：超出时淘汰最早气泡，防止嵌入式设备长时间运行内存膨胀 */
#define CHAT_MAX_BUBBLES 50

/**
 * @brief 聊天视图向上层业务模块派发会话与消息操作的回调函数表
 */
typedef struct {
    void (*on_select_session)(const char *channel, session_type_t type, const user_info_t *peer); /* on_select_session: 切换会话后通知业务层加载历史记录 */
    void (*on_send_message)(const char *channel, session_type_t type,
                            const user_info_t *peer, const char *text);                            /* on_send_message: 向当前会话发送文本消息 */
    void (*on_clear_ai_history)(void);                                                             /* on_clear_ai_history: 清空云端 AI 多轮对话记忆 */
    void (*on_invite_gomoku)(const char *target_account, const char *target_name);                 /* on_invite_gomoku: 向当前好友或聊天室发起五子棋邀请 */
} view_chat_callbacks_t;

/**
 * @brief  创建双栏聊天主视图（左栏会话列表 + 右栏消息对话区）并注册主题监听
 * @param  parent  父容器对象指针
 * @param  cbs     聊天业务回调函数表指针
 * @return 聊天视图根容器对象指针
 */
lv_obj_t *view_chat_create(lv_obj_t *parent, const view_chat_callbacks_t *cbs);

/**
 * @brief  刷新左侧在线好友会话列表（自动过滤本机账号并置顶 AI 助手与公共聊天室）
 * @param  users         在线用户数组首地址
 * @param  count         在线用户总数
 * @param  self_account  本机当前登录账号字符串
 */
void view_chat_update_contacts(const user_info_t *users, int count, const char *self_account);

/**
 * @brief  切换到指定会话，更新顶栏标题/操作按钮并清空当前气泡区
 * @param  type  目标会话类型枚举值
 * @param  peer  私聊对端用户信息结构体指针（非私聊模式可为 NULL）
 */
void view_chat_open_session(session_type_t type, const user_info_t *peer);

/* 共享面板从 AI 助手返回聊天时，恢复最近的群聊或私聊。 */
void view_chat_resume_regular_session(void);

/**
 * @brief  清空当前消息滚动区中的所有气泡及加载提示控件
 */
void        view_chat_clear_messages(void);

/**
 * @brief  在消息滚动区末尾追加一条带时间戳的聊天气泡并滚动至底部
 * @param  sender_name  发送者名称
 * @param  content      消息正文内容
 * @param  is_self      true 为本端消息（右对齐主题色）；false 为对端消息（左对齐浅灰底）
 */
void        view_chat_append_message(const char *sender_name, const char *content, bool is_self);

/**
 * @brief  控制 AI 异步响应等待指示条（旋转加载器 + 提示文字）的显示与销毁
 * @param  loading  true 显示等待提示；false 移除等待提示
 */
void        view_chat_set_loading(bool loading);

/**
 * @brief  获取当前选中会话的频道标识符
 * @return 当前频道只读字符串指针（"ai"、"chatroom" 或好友账号）
 */
const char *view_chat_current_channel(void);

#endif /* __VIEW_CHAT_H__ */
