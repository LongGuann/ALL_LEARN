/* ============================================================
 * 练习 2 的测试台（行为部分；符号可见性由 check.py 用 nm 检查）
 *
 * 手工跑：
 *   cd Preview
 *   gcc -O2 -Wall -Wextra -DTEST_NO_MAIN -I exercises -o /tmp/h2 tools/harness/harness_ex2.c
 *   /tmp/h2
 * ============================================================ */
#include <stddef.h>
#include <stdio.h>

#include "ex2_static.c"         /* 你的实现 */

static int g_pass = 0, g_fail = 0;

static void check(int cond, const char *what) {
    if (cond) {
        g_pass++;
    } else {
        g_fail++;
        printf("  [失败] %s\n", what);
    }
}

int main(void) {
    puts("========== 练习 2 · static ==========\n");

    /* ------------- 任务 A + B：取号机 ------------- */
    puts("任务 A / B · next_ticket / reset_tickets");

    reset_tickets();
    check(next_ticket() == 1, "重置之后，第一次调用应该是 1");
    check(next_ticket() == 2, "第二次应该是 2");
    check(next_ticket() == 3, "第三次应该是 3（说明它真的记住了上一次）");

    reset_tickets();
    check(next_ticket() == 1, "再次重置后，应该重新从 1 开始");
    check(next_ticket() == 2, "重置后第二次应该是 2");

    {   /* 连着要 100 张票，中途错一个就报出来 */
        reset_tickets();
        int bad_at = 0;
        for (int i = 1; i <= 100; i++) {
            int got = next_ticket();
            if (got != i) { bad_at = i; break; }
        }
        if (bad_at == 0) {
            g_pass++;
        } else {
            g_fail++;
            printf("  [失败] 连续取号应该在第 %d 次拿到 %d\n", bad_at, bad_at);
        }
    }
    puts("");

    /* ------------- 任务 C：历史最大值 ------------- */
    puts("任务 C · running_max");

    /* 故意先喂负数。
     * 如果你把"历史最大值"写成 static int m = 0; 那第一个结果就是 0 —— 
     * 而正确的答案应该是 -5。这是 static 局部变量最典型的初值坑。 */
    check(running_max(-5) == -5, "第一个数是 -5，历史最大值就该是 -5（不是 0！）");
    check(running_max(-1) == -1, "-1 比 -5 大，历史最大值变成 -1");
    check(running_max(3) == 3, "3 更大，历史最大值变成 3");
    check(running_max(7) == 7, "7 更大，变成 7");
    check(running_max(2) == 7, "2 比 7 小，历史最大值应该还是 7");
    check(running_max(9) == 9, "9 更大，变成 9");
    check(running_max(5) == 9, "5 更小，还是 9");
    puts("");

    /* ------------- 任务 D：可见性（行为部分）------------- */
    puts("任务 D · 可见性");
    check(call_helper() == 70, "call_helper() 应该返回 7 * 10 = 70");
    puts("  （helper_only_local 是不是真的「只在本文件可见」，由 check.py 用 nm 检查）");
    puts("");

    printf("__RESULT__ pass=%d fail=%d\n", g_pass, g_fail);
    /* 显式冲刷 stdout：ASan 在退出时报告问题会直接 _exit，
     * 不冲刷的话缓冲区里的输出就丢了（管道/文件是块缓冲）。*/
    fflush(stdout);
    return g_fail == 0 ? 0 : 1;
}
