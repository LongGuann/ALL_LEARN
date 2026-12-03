/**
 * @file    chat_store.c
 * @brief   本地聊天记录持久化存储实现
 * @details 基于 Linux 底层文件 IO（open/read/write/lseek）读写定长结构体记录，
 *          写入加排他锁（LOCK_EX）、读取加共享锁（LOCK_SH）防止并发读写错位。
 */

#include "chat_store.h"

#include <errno.h>
#include <fcntl.h>
#include <stdio.h>
#include <string.h>
#include <sys/file.h>
#include <sys/stat.h>
#include <time.h>
#include <unistd.h>

#include "log.h"

/**
 * @brief  构造指定账号与会话频道对应的本地存储文件路径，并确保 logs 目录存在
 * @param  self_account  当前用户账号（为空时默认 "guest"）
 * @param  channel       会话频道标识（为空时默认 "default"）
 * @param  out           输出路径缓冲区
 * @param  out_sz        输出缓冲区字节大小
 */
static void build_store_path(const char *self_account, const char *channel,
                             char *out, size_t out_sz)
{
    mkdir("logs", 0755);
    snprintf(out, out_sz, "logs/chat_%s_%s.dat",
             (self_account && self_account[0]) ? self_account : "guest",
             (channel && channel[0]) ? channel : "default");
}

/**
 * @brief  以原子追加与排他文件锁方式持久化单条聊天记录
 * @param  self_account  当前用户账号
 * @param  channel       会话频道标识
 * @param  sender        发送者显示名称
 * @param  content       消息正文（不可为空串）
 * @param  is_self       是否为本端发出消息
 * @return 0 写入完整记录成功，-1 参数无效或文件 IO 失败
 */
int chat_store_append(const char *self_account, const char *channel,
                      const char *sender, const char *content, bool is_self)
{
    if (!channel || !content || content[0] == '\0') {
        return -1;
    }

    char path[256]; /* path: 目标会话持久化数据文件路径 */
    build_store_path(self_account, channel, path, sizeof(path));

    int fd = open(path, O_WRONLY | O_CREAT | O_APPEND, 0644); /* fd: 追加写入文件描述符 */
    if (fd < 0) {
        LOG_W("[ChatStore] 打开文件失败 %s: %s", path, strerror(errno));
        return -1;
    }

    flock(fd, LOCK_EX);

    chat_record_t rec; /* rec: 待落盘的定长聊天记录结构体 */
    memset(&rec, 0, sizeof(rec));
    snprintf(rec.sender, sizeof(rec.sender), "%s", sender ? sender : "");
    snprintf(rec.content, sizeof(rec.content), "%s", content);
    rec.is_self   = is_self ? 1 : 0;
    rec.timestamp = (int64_t)time(NULL);

    ssize_t n = write(fd, &rec, sizeof(rec)); /* n: 实际写入字节数 */
    flock(fd, LOCK_UN);
    close(fd);

    return (n == (ssize_t)sizeof(rec)) ? 0 : -1;
}

/**
 * @brief  读取指定会话末尾最近 max_count 条历史记录（时间升序）
 * @param  self_account  当前用户账号
 * @param  channel       会话频道标识
 * @param  out_records   输出记录数组指针
 * @param  max_count     最多加载的记录条数
 * @return 实际加载成功的记录条数
 */
int chat_store_load_recent(const char *self_account, const char *channel,
                           chat_record_t *out_records, int max_count)
{
    if (!channel || !out_records || max_count <= 0) {
        return 0;
    }

    char path[256]; /* path: 目标会话持久化数据文件路径 */
    build_store_path(self_account, channel, path, sizeof(path));

    int fd = open(path, O_RDONLY); /* fd: 只读文件描述符 */
    if (fd < 0) {
        return 0;
    }

    flock(fd, LOCK_SH);

    /* 按定长记录大小反推文件总条数与尾部起始偏移，避免整文件扫描 */
    off_t file_size = lseek(fd, 0, SEEK_END);                                             /* file_size: 数据文件当前总字节数 */
    int total_recs  = (file_size > 0) ? (int)(file_size / (off_t)sizeof(chat_record_t)) : 0; /* total_recs: 文件内完整记录总条数 */
    int start_idx   = (total_recs > max_count) ? (total_recs - max_count) : 0;            /* start_idx: 需开始读取的首条记录索引 */
    int to_read     = total_recs - start_idx;                                             /* to_read: 计划读取的记录条数 */

    int count = 0; /* count: 实际成功读入 out_records 的记录计数 */
    if (to_read > 0) {
        lseek(fd, (off_t)start_idx * (off_t)sizeof(chat_record_t), SEEK_SET);
        while (count < to_read &&
               read(fd, &out_records[count], sizeof(chat_record_t)) == (ssize_t)sizeof(chat_record_t)) {
            count++;
        }
    }

    flock(fd, LOCK_UN);
    close(fd);
    return count;
}
