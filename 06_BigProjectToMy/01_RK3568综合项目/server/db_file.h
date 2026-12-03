/**
 * @file    db_file.h
 * @brief   基于 POSIX 文件 I/O 与 flock 文件锁的用户数据持久化接口
 * @details 采用定长二进制记录顺序存储于本地数据文件，读操作加共享锁（LOCK_SH），写操作加排他锁（LOCK_EX）保障并发一致性。
 */

#ifndef __DB_FILE_H__
#define __DB_FILE_H__

#include <stdint.h>

/**
 * @brief 持久化落盘的定长用户记录结构体（164 字节）
 */
typedef struct {
    char     account[32];   /* account  : 用户唯一登录账号（以 '\0' 结尾） */
    char     password[32];  /* password : 用户登录口令（以 '\0' 结尾） */
    char     nickname[32];  /* nickname : 用户展示昵称 */
    char     signature[64]; /* signature: 用户个性签名 */
    uint8_t  avatar_id;     /* avatar_id: 预设头像编号，取值范围 0 ~ 7 */
    uint8_t  reserved[3];   /* reserved : 4 字节对齐填充保留位 */
} db_user_record_t;

/**
 * @brief  初始化用户数据文件路径，若父目录或数据文件不存在则自动创建
 * @param  db_path  数据文件路径（如 "data/users.dat"）
 * @return 0 成功，-1 参数非法、创建目录失败或打开文件失败
 */
int db_init(const char *db_path);

/**
 * @brief  按账号在持久化文件中查找用户记录（持共享锁 LOCK_SH）
 * @param  account  待查找的用户账号
 * @param  out      输出查找到的用户记录指针，传入 NULL 时仅检测账号是否存在
 * @return 1 找到记录，0 未找到，-1 参数非法或文件 I/O 出错
 */
int db_user_find(const char *account, db_user_record_t *out);

/**
 * @brief  在排他锁保护下原子完成账号查重并追加写入新用户记录
 * @param  rec  待注册的用户记录指针（account 与 password 字段非空）
 * @return 0 注册成功，1 账号已存在，-1 参数非法或文件 I/O 出错
 */
int db_user_register(const db_user_record_t *rec);

/**
 * @brief  校验指定账号与登录密码是否匹配
 * @param  account   待校验的用户账号
 * @param  password  待校验的登录密码
 * @param  out       校验通过时输出完整用户记录，可为 NULL
 * @return 1 校验通过，0 账号不存在或密码不匹配，-1 参数非法或文件 I/O 出错
 */
int db_user_verify(const char *account, const char *password, db_user_record_t *out);

/**
 * @brief  在排他锁保护下原地覆写指定账号的个性签名与头像编号
 * @param  account    目标用户账号
 * @param  signature  新个性签名字符串，传入 NULL 表示保持原值不变
 * @param  avatar_id  新头像编号，传入负值表示保持原值不变
 * @return 0 更新成功，1 目标账号不存在，-1 参数非法或文件 I/O 出错
 */
int db_user_update_profile(const char *account, const char *signature, int avatar_id);

#endif /* __DB_FILE_H__ */
