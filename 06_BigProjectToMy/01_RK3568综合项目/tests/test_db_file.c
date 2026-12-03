#include <assert.h>
#include <stdio.h>
#include <string.h>
#include <unistd.h>

#include "db_file.h"
#include "log.h"

#define TEST_DB_PATH "data/test_users.dat"

int main(void)
{
    log_init(LOG_LEVEL_DEBUG, NULL);
    LOG_I("====== Phase 2.1 db_file (Linux 文件 IO + flock) 单元测试开始 ======");

    /* 清理上一次残余的测试文件 */
    unlink(TEST_DB_PATH);

    assert(db_init(TEST_DB_PATH) == 0);

    /* 1. 空库查找应返回 0 (不存在) */
    db_user_record_t out;
    assert(db_user_find("alice", &out) == 0);
    LOG_I("[PASS] 1. 空库查询未找到");

    /* 2. 注册两位用户 */
    db_user_record_t u1;
    memset(&u1, 0, sizeof(u1));
    snprintf(u1.account, sizeof(u1.account), "alice");
    snprintf(u1.password, sizeof(u1.password), "123456");
    snprintf(u1.nickname, sizeof(u1.nickname), "Alice");
    snprintf(u1.signature, sizeof(u1.signature), "Hello RK3568!");
    u1.avatar_id = 1;

    db_user_record_t u2;
    memset(&u2, 0, sizeof(u2));
    snprintf(u2.account, sizeof(u2.account), "bob");
    snprintf(u2.password, sizeof(u2.password), "abcdef");
    snprintf(u2.nickname, sizeof(u2.nickname), "Bob");
    snprintf(u2.signature, sizeof(u2.signature), "Embedded Linux");
    u2.avatar_id = 2;

    assert(db_user_register(&u1) == 0);
    assert(db_user_register(&u2) == 0);
    LOG_I("[PASS] 2. 新用户注册落盘成功");

    /* 3. 重复注册同一账号必须被拦截并返回 1 */
    assert(db_user_register(&u1) == 1);
    LOG_I("[PASS] 3. 重复账号注册拦截成功");

    /* 4. 登录密码校验 (正确 -> 1, 错密码 -> 0, 错账号 -> 0) */
    memset(&out, 0, sizeof(out));
    assert(db_user_verify("alice", "123456", &out) == 1);
    assert(strcmp(out.nickname, "Alice") == 0);
    assert(out.avatar_id == 1);

    assert(db_user_verify("alice", "wrong_pwd", NULL) == 0);
    assert(db_user_verify("nobody", "123456", NULL) == 0);
    LOG_I("[PASS] 4. 登录鉴权校验通过 (ACK=1 / ACK=0)");

    /* 5. 原地修改第一位用户 (alice) 的签名和头像，并确认不会破坏第二位用户 (bob)！ */
    assert(db_user_update_profile("alice", "New Signature 2026!", 5) == 0);
    assert(db_user_update_profile("nobody", "xxx", 3) == 1);

    memset(&out, 0, sizeof(out));
    assert(db_user_find("alice", &out) == 1);
    assert(strcmp(out.signature, "New Signature 2026!") == 0);
    assert(out.avatar_id == 5);
    assert(strcmp(out.password, "123456") == 0); /* 密码不能被改坏 */

    memset(&out, 0, sizeof(out));
    assert(db_user_find("bob", &out) == 1);
    assert(strcmp(out.signature, "Embedded Linux") == 0);
    assert(out.avatar_id == 2);
    LOG_I("[PASS] 5. 原地 lseek 更新签名/头像成功且未污染相邻记录");

    unlink(TEST_DB_PATH);
    LOG_I("====== 恭喜！Phase 2.1 db_file 全部测试通过！ ======");
    log_close();
    return 0;
}
