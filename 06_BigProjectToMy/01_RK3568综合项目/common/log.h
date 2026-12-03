/**
 * @file    log.h
 * @brief   分级日志输出模块接口定义
 * @details 支持终端 ANSI 彩色输出与可选本地文件追加落盘，内部通过互斥锁保证多线程并发写入安全。
 */

#ifndef __LOG_H__
#define __LOG_H__

#include <stdio.h>

/**
 * @brief 日志输出严重级别枚举，数值越小级别越低
 */
typedef enum {
    LOG_LEVEL_DEBUG = 0, /* LOG_LEVEL_DEBUG: 调试级别，用于开发排查与详细状态跟踪 */
    LOG_LEVEL_INFO  = 1, /* LOG_LEVEL_INFO : 常规信息级别，记录关键业务与生命周期事件 */
    LOG_LEVEL_WARN  = 2, /* LOG_LEVEL_WARN : 告警级别，记录可恢复异常或边界触发事件 */
    LOG_LEVEL_ERROR = 3  /* LOG_LEVEL_ERROR: 错误级别，记录系统调用失败或不可恢复故障 */
} log_level_t;

/**
 * @brief  初始化日志模块，配置最低输出级别及可选日志文件
 * @param  level     最低输出级别，低于此级别的日志将被过滤忽略
 * @param  file_path 日志文件路径，传入 NULL 或空字符串时仅输出到终端 stderr
 * @return 0 表示初始化成功，-1 表示打开日志文件失败
 */
int log_init(log_level_t level, const char *file_path);

/**
 * @brief  刷新并关闭日志模块持有的文件句柄
 */
void log_close(void);

/**
 * @brief  运行时动态调整日志最低输出级别
 * @param  level  新的最低输出级别
 */
void log_set_level(log_level_t level);

/**
 * @brief  格式化并输出一条带时间戳、级别和源码位置的日志记录
 * @param  level  当前日志级别
 * @param  file   调用处源文件路径（通常由 __FILE__ 提供）
 * @param  line   调用处源码行号（通常由 __LINE__ 提供）
 * @param  fmt    printf 风格格式化字符串
 */
void log_write(log_level_t level, const char *file, int line, const char *fmt, ...)
    __attribute__((format(printf, 4, 5)));

/* 日志分级输出快捷宏，自动注入源码文件名与行号 */
#define LOG_D(fmt, ...) log_write(LOG_LEVEL_DEBUG, __FILE__, __LINE__, fmt, ##__VA_ARGS__)
#define LOG_I(fmt, ...) log_write(LOG_LEVEL_INFO,  __FILE__, __LINE__, fmt, ##__VA_ARGS__)
#define LOG_W(fmt, ...) log_write(LOG_LEVEL_WARN,  __FILE__, __LINE__, fmt, ##__VA_ARGS__)
#define LOG_E(fmt, ...) log_write(LOG_LEVEL_ERROR, __FILE__, __LINE__, fmt, ##__VA_ARGS__)

#endif /* __LOG_H__ */
