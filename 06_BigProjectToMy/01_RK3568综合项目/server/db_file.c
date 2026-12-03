/**
 * @file    db_file.c
 * @brief   基于 POSIX 文件 I/O 与 flock 文件锁的用户持久化存储实现
 * @details 所有写操作均在单次 LOCK_EX 排他锁临界区内完成查重或原地回退覆写，避免并发 TOCTOU 竞态。
 */

#include "db_file.h"

#include <errno.h>
#include <fcntl.h>
#include <libgen.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/file.h>
#include <sys/stat.h>
#include <unistd.h>

#include "log.h"

/* g_db_path: 用户持久化二进制数据文件路径，默认 "data/users.dat" */
static char g_db_path[256] = "data/users.dat";

/**
 * @brief  确保目标文件路径的父级目录存在，不存在时以 0755 权限创建
 * @param  file_path  数据文件完整或相对路径
 * @return 0 目录已就绪，-1 创建目录失败
 */
static int ensure_parent_dir(const char *file_path)
{
    char tmp[256]; /* tmp: 供 dirname() 就地修改的路径副本缓冲区 */
    snprintf(tmp, sizeof(tmp), "%s", file_path);
    char *dir = dirname(tmp); /* dir: 解析出的父目录路径指针 */
    if (dir && strcmp(dir, ".") != 0 && strcmp(dir, "/") != 0) {
        if (mkdir(dir, 0755) != 0 && errno != EEXIST) {
            LOG_E("创建目录失败 %s: %s", dir, strerror(errno));
            return -1;
        }
    }
    return 0;
}

/**
 * @brief  初始化用户数据存储文件，确保父目录和数据文件均可正常访问
 * @param  db_path  用户数据文件路径
 * @return 0 成功，-1 参数非法或文件系统操作失败
 */
int db_init(const char *db_path)
{
    if (!db_path || db_path[0] == '\0') {
        return -1;
    }
    snprintf(g_db_path, sizeof(g_db_path), "%s", db_path);

    if (ensure_parent_dir(g_db_path) != 0) {
        return -1;
    }

    int fd = open(g_db_path, O_RDWR | O_CREAT, 0644); /* fd: 用于探测或创建数据文件的临时描述符 */
    if (fd < 0) {
        LOG_E("打开用户数据库失败 %s: %s", g_db_path, strerror(errno));
        return -1;
    }
    close(fd);
    LOG_I("用户数据库已就绪: %s (单条记录 %zu 字节)", g_db_path, sizeof(db_user_record_t));
    return 0;
}

/**
 * @brief  按账号顺序扫描数据文件查找用户记录，持共享锁允许并发读取
 * @param  account  待查找的用户账号
 * @param  out      找到时回填用户记录的目标缓冲区，可为 NULL
 * @return 1 找到，0 未找到，-1 参数非法或打开文件失败
 */
int db_user_find(const char *account, db_user_record_t *out)
{
    if (!account || account[0] == '\0') {
        return -1;
    }

    int fd = open(g_db_path, O_RDONLY); /* fd: 只读模式打开的数据文件描述符 */
    if(fd < 0) {
        perror("fd open failed");
        return -1;
    }

    /* 申请共享锁，允许多个读操作并发执行并阻塞写操作 */
    flock(fd, LOCK_SH);

    db_user_record_t rec; /* rec: 顺序读取时的单条用户记录缓冲区 */
    int found = 0;        /* found: 命中标志（1 已找到，0 未找到） */
    while(read(fd, &rec, sizeof(rec)) == (ssize_t)sizeof(rec)) {
        if(strncmp(rec.account, account, sizeof(rec.account)) == 0) {
            if(out) {
                *out = rec;
            }
            found = 1;
            break;
        }
    }

    flock(fd, LOCK_UN);
    close(fd);
    return found;
}

/**
 * @brief  注册新用户，在单次排他锁内完成全表查重与文件尾追加写入
 * @param  rec  待落盘的用户记录结构体指针
 * @return 0 注册成功，1 账号已存在，-1 参数非法或文件 I/O 失败
 */
int db_user_register(const db_user_record_t *rec)
{
    if (!rec || rec->account[0] == '\0' || rec->password[0] == '\0') {
        return -1;
    }

    int fd = open(g_db_path, O_RDWR | O_CREAT, 0644); /* fd: 读写模式打开的数据文件描述符 */
    if(fd < 0) {
        perror("fd open failed!");
        return -1;
    }

    /* 在同一次 LOCK_EX 排他锁临界区内执行查重与追加，消除并发注册 TOCTOU 竞态 */
    flock(fd, LOCK_EX);
    db_user_record_t existing; /* existing: 查重遍历读取的已有记录 */
    int exists = 0;            /* exists: 账号重复标志（1 已存在，0 未冲突） */
    while(read(fd, &existing, sizeof(existing)) == (ssize_t)sizeof(existing)) {
        if(strncmp(existing.account, rec->account, sizeof(existing.account)) == 0) {
            exists = 1;
            break;
        }
    }
    int ret = 0; /* ret: 函数返回状态码（0 成功，1 重复，-1 写入异常） */
    if(exists) {
        ret = 1;
    } else {
        /* 显式定位至文件末尾，避免残留尾碎字节影响记录对齐 */
        lseek(fd, 0, SEEK_END);
        ssize_t n = write(fd, rec, sizeof(*rec)); /* n: 实际写入字节数 */
        if(n != (ssize_t)sizeof(*rec)) {
            ret = -1;
        }
    }
    flock(fd, LOCK_UN);
    close(fd);
    return ret;
}

/**
 * @brief  查询账号记录并比对登录密码
 * @param  account   用户登录账号
 * @param  password  用户输入的明文密码
 * @param  out       鉴权通过时输出完整记录，可为 NULL
 * @return 1 鉴权通过，0 账号不存在或密码不匹配，-1 参数非法或底层 I/O 异常
 */
int db_user_verify(const char *account, const char *password, db_user_record_t *out)
{
    if (!account || !password) {
        return -1;
    }

    db_user_record_t rec;                  /* rec: 从数据文件查出的目标用户记录 */
    int ret = db_user_find(account, &rec); /* ret: 账号查询结果（1 找到，0 不存在，-1 出错） */
    if(ret < 0) {
        return -1;
    } else if(ret == 0) {
        return 0;
    }
    if(strncmp(rec.password, password, sizeof(rec.password)) == 0) {
        if(out != NULL) {
            *out = rec;
        }
        return 1;
    } return 0;
}

/**
 * @brief  按账号定位记录并在排他锁保护下原地更新个性签名与头像编号
 * @param  account    目标用户账号
 * @param  signature  新个性签名，传 NULL 则保留原签名
 * @param  avatar_id  新头像编号，传负值则保留原头像
 * @return 0 更新成功，1 目标账号不存在，-1 参数非法或写回失败
 */
int db_user_update_profile(const char *account, const char *signature, int avatar_id)
{
    if (!account || account[0] == '\0') {
        return -1;
    }

    int fd = open(g_db_path, O_RDWR); /* fd: 读写模式打开的数据文件描述符 */
    if(fd < 0) {
        perror("fd open is failed");
        return -1;
    }

    flock(fd, LOCK_EX);
    db_user_record_t rec; /* rec: 顺序读取并原地修改的用户记录缓冲 */
    int ret = 1;          /* ret: 更新结果（默认 1 表示未找到账号，0 成功，-1 写失败） */
    while(read(fd, &rec, sizeof(rec)) == (ssize_t)sizeof(rec)) {
        if(strncmp(rec.account, account, sizeof(rec.account)) == 0) {
            if(signature != NULL) {
                snprintf(rec.signature, sizeof(rec.signature), "%s", signature);
            }
            if(avatar_id >= 0) {
                rec.avatar_id = (uint8_t)avatar_id;
            }
            /* read() 已将文件偏移前移一条记录长度，相对回退 sizeof(rec) 实现原地覆写 */
            lseek(fd, -(off_t)sizeof(rec), SEEK_CUR);

            ssize_t write_return = write(fd, &rec, sizeof(rec)); /* write_return: 覆写操作实际写入字节数 */
            ret = (write_return == (ssize_t)sizeof(rec)) ? 0 : -1;
            break;
        }
    }
    flock(fd, LOCK_UN);
    close(fd);
    return ret;
}
