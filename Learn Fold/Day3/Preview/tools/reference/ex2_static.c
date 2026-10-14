/* ============================================================
 * 练习 2 的参考实现
 *
 * 想把这份跑起来：python3 tools/check.py ex2 --reference
 * ============================================================ */
#include <stddef.h>

/* ------------------------------------------------------------
 * 任务 A / B：
 *
 * 如果计数写成 next_ticket 里的 static 局部变量，reset_tickets 就够不着它
 * —— static 局部变量只属于那一个函数，外面谁也看不见。
 *
 * 想"两个函数共用，但别的文件看不见"，就得把它提升到文件作用域，
 * 再配上 static：这就是 static 的第二种意思（内部链接）。
 *
 * 这个取舍值得记一辈子：static 局部 = 只有本函数能用；
 * static 全局 = 本文件都能用，别的文件不能。
 * ------------------------------------------------------------ */
static int g_ticket = 0;

int next_ticket(void) {
    g_ticket++;
    return g_ticket;
}

void reset_tickets(void) {
    g_ticket = 0;
}

/* ------------------------------------------------------------
 * 任务 C：这里反而是 static 局部变量的正牌用法 ——
 * 状态只属于这一个函数，外头谁也用不着，也就不用给 reset 留门。
 *
 * 顺便解决"初值是 0、结果全是负数"的坑：用 seen_any 记住
 * "到底有没有收到过数"，没有的话就把第一个数当成最大值。
 * ------------------------------------------------------------ */
int running_max(int x) {
    static int seen_any = 0;
    static int best = 0;
    if (!seen_any || x > best) {
        best = x;
        seen_any = 1;
    }
    return best;
}

/* ------------------------------------------------------------
 * 任务 D：helper_only_local 加上 static，就只在本文件可见了。
 * call_helper 保持全局，别的文件能调它，它自己内部照常调 helper。
 * ------------------------------------------------------------ */
static int helper_only_local(void) {
    return 7;
}

int call_helper(void) {
    return helper_only_local() * 10;
}

/* 任务 E 用的那个小函数：写不写 inline，-O2 下都会被内联 */
static inline int tiny(int x) { return x + 1; }
