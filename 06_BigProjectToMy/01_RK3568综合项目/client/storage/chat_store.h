/**
 * @file    chat_store.h
 * @brief   本地聊天记录持久化存储接口声明
 * @details 采用定长二进制记录按会话分文件存储（logs/chat_<self_account>_<channel>.dat），
 *          通过 flock 建议锁保证多进程或并发读写一致性。
 */

#ifndef __CHAT_STORE_H__
#define __CHAT_STORE_H__

#include <stdbool.h>
#include <stdint.h>

/**
 * @brief  单条持久化聊天记录定长结构体
 */
typedef struct {
    char    sender[32];   /* sender: 发送者昵称或账号字符串（含结束符） */
    char    content[512]; /* content: UTF-8 聊天消息正文（含结束符） */
    uint8_t is_self;      /* is_self: 是否为本端发出消息（1 本端，0 对端或系统） */
    int64_t timestamp;    /* timestamp: 记录落盘时的 Unix 秒级时间戳 */
} chat_record_t;

/**
 * @brief  向指定会话的本地存储文件末尾追加一条聊天记录
 * @param  self_account  当前登录用户账号（空时归入 "guest"）
 * @param  channel       会话频道标识（如 "chatroom"、"ai" 或对端账号）
 * @param  sender        发送者显示名称
 * @param  content       消息正文（不可为空串）
 * @param  is_self       是否为本端发送的消息
 * @return 0 写入成功，-1 参数无效或文件 IO 失败
 */
int chat_store_append(const char *self_account, const char *channel,
                      const char *sender, const char *content, bool is_self);

/**
 * @brief  从本地磁盘加载指定会话最近的若干条历史记录（按时间从旧到新排列）
 * @param  self_account  当前登录用户账号
 * @param  channel       会话频道标识
 * @param  out_records   调用方提供的输出记录数组缓冲区
 * @param  max_count     缓冲区可容纳的最大记录条数
 * @return 实际读取到的历史记录条数（无记录或参数无效返回 0）
 */
int chat_store_load_recent(const char *self_account, const char *channel,
                           chat_record_t *out_records, int max_count);

#endif /* __CHAT_STORE_H__ */
