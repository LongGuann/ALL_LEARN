/**
 * @file    log.c
 * @brief   分级日志输出模块实现
 * @details 使用 POSIX 互斥锁保护文件句柄与输出流，确保多线程并发写日志时不发生行交错。
 */

#include "log.h"

#include <stdarg.h>
#include <string.h>
#include <time.h>
#include <pthread.h>

/* 日志模块运行态全局控制变量 */
static pthread_mutex_t g_log_mutex = PTHREAD_MUTEX_INITIALIZER; /* g_log_mutex: 日志输出与状态切换互斥锁 */
static log_level_t     g_log_level = LOG_LEVEL_DEBUG;           /* g_log_level: 当前生效的最低输出日志级别 */
static FILE           *g_log_fp    = NULL;                      /* g_log_fp: 日志文件流指针，NULL 表示仅输出终端 */

/* g_level_names: 与 log_level_t 枚举值一一对应的等宽级别标签字符串 */
static const char *g_level_names[] = { "DEBUG", "INFO ", "WARN ", "ERROR" };

/* g_level_colors: 与 log_level_t 枚举值一一对应的终端 ANSI 前景色转义序列 */
static const char *g_level_colors[] = {
    "\033[36m", /* DEBUG: 青色 */
    "\033[32m", /* INFO : 绿色 */
    "\033[33m", /* WARN : 黄色 */
    "\033[31m"  /* ERROR: 红色 */
};

/**
 * @brief  从完整路径中提取纯文件名，避免日志前缀冗长
 * @param  path  原始文件路径字符串
 * @return 指向文件名起始位置的指针
 */
static const char *path_basename(const char *path)
{
    const char *slash = strrchr(path, '/');
    return slash ? (slash + 1) : path;
}

/**
 * @brief  初始化日志模块，设置日志级别并可选打开追加模式日志文件
 * @param  level     最低输出级别
 * @param  file_path 日志文件路径，传入 NULL 或空串则仅输出至终端
 * @return 0 成功，-1 打开日志文件失败
 */
int log_init(log_level_t level, const char *file_path)
{
    pthread_mutex_lock(&g_log_mutex);
    g_log_level = level;

    /* 重复初始化时先关闭旧文件流，避免文件描述符泄漏 */
    if (g_log_fp) {
        fclose(g_log_fp);
        g_log_fp = NULL;
    }
    if (file_path && file_path[0] != '\0') {
        g_log_fp = fopen(file_path, "a");
        if (!g_log_fp) {
            pthread_mutex_unlock(&g_log_mutex);
            return -1;
        }
    }
    pthread_mutex_unlock(&g_log_mutex);
    return 0;
}

/**
 * @brief  刷新并关闭日志文件句柄，释放底层流资源
 */
void log_close(void)
{
    pthread_mutex_lock(&g_log_mutex);
    if (g_log_fp) {
        fflush(g_log_fp);
        fclose(g_log_fp);
        g_log_fp = NULL;
    }
    pthread_mutex_unlock(&g_log_mutex);
}

/**
 * @brief  动态更新全局最低日志输出级别
 * @param  level  新的日志级别阈值
 */
void log_set_level(log_level_t level)
{
    pthread_mutex_lock(&g_log_mutex);
    g_log_level = level;
    pthread_mutex_unlock(&g_log_mutex);
}

/**
 * @brief  格式化并输出单条日志到终端及可选日志文件
 * @param  level  当前日志级别
 * @param  file   调用处源文件路径
 * @param  line   调用处源码行号
 * @param  fmt    printf 风格格式化模板字符串
 */
void log_write(log_level_t level, const char *file, int line, const char *fmt, ...)
{
    if (level < g_log_level) {
        return;
    }

    time_t now = time(NULL);    /* now: 当前 Unix 时间戳（秒） */
    struct tm tm_now;           /* tm_now: 线程安全转换后的本地日历时间 */
    localtime_r(&now, &tm_now);

    char time_buf[32];          /* time_buf: 格式化后的时间前缀缓冲区（YYYY-MM-DD HH:MM:SS） */
    strftime(time_buf, sizeof(time_buf), "%Y-%m-%d %H:%M:%S", &tm_now);

    const char *base = path_basename(file); /* base: 去除目录前缀后的源文件名 */

    pthread_mutex_lock(&g_log_mutex);

    /* 输出至标准错误流并附带 ANSI 颜色转义码 */
    fprintf(stderr, "%s[%s][%s][%s:%d] ",
            g_level_colors[level], time_buf, g_level_names[level], base, line);
    va_list args;
    va_start(args, fmt);
    vfprintf(stderr, fmt, args);
    va_end(args);
    fprintf(stderr, "\033[0m\n");

    /* 日志文件不写入 ANSI 转义控制符，便于文本检索与解析 */
    if (g_log_fp) {
        fprintf(g_log_fp, "[%s][%s][%s:%d] ",
                time_buf, g_level_names[level], base, line);
        va_start(args, fmt);
        vfprintf(g_log_fp, fmt, args);
        va_end(args);
        fprintf(g_log_fp, "\n");
        fflush(g_log_fp);
    }

    pthread_mutex_unlock(&g_log_mutex);
}
