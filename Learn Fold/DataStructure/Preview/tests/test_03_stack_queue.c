/* ============================================================
 * 03 · 栈与队列测试台
 *
 * 覆盖 LIFO/FIFO、满/空边界、环形回绕、括号匹配、后缀表达式。
 * 运行：
 *   gcc -std=c11 -O2 -Wall -Wextra -Wpedantic -o /tmp/t03 tests/test_03_stack_queue.c
 *   /tmp/t03
 * 含 ASan：
 *   bash tests/run_tests.sh 03
 * ============================================================ */
#define DS_NO_MAIN
#include "../examples/03_stack_queue.c"

#include <stdio.h>

static int g_pass = 0;
static int g_fail = 0;

static void check(int cond, const char *what)
{
    if (cond) {
        g_pass++;
    } else {
        g_fail++;
        printf("  [失败] %s\n", what);
    }
}

static void test_stack_basic(void)
{
    puts("栈：初始化 / 满 / 空 / LIFO");
    IntStack s;
    check(stack_init(&s, 0) == -1, "cap=0 的栈应该初始化失败");
    check(s.data == NULL && s.cap == 0 && s.top == 0,
          "初始化失败时字段应该归零");

    check(stack_init(&s, 4) == 0, "cap=4 初始化成功");
    check(stack_is_empty(&s), "新栈是空的");
    check(stack_len(&s) == 0, "新栈 len 是 0");

    int out = 12345;
    check(stack_pop(&s, &out) == -1, "空栈 pop 失败");
    check(out == 12345, "空栈 pop 不能改 out");
    check(stack_peek(&s, &out) == -1, "空栈 peek 失败");
    check(out == 12345, "空栈 peek 不能改 out");

    for (int i = 1; i <= 4; i++) {
        check(stack_push(&s, i * 10) == 0, "push 应该成功");
        check(stack_len(&s) == (size_t)i, "push 后 len 增加");
    }
    check(stack_push(&s, 50) == -1, "满栈 push 失败");
    check(stack_len(&s) == 4, "失败的 push 不能改 len");

    check(stack_peek(&s, &out) == 0 && out == 40, "peek 看到栈顶 40");
    check(stack_len(&s) == 4, "peek 不改变 len");

    int want[] = { 40, 30, 20, 10 };
    for (int i = 0; i < 4; i++) {
        check(stack_pop(&s, &out) == 0, "pop 应该成功");
        check(out == want[i], "pop 顺序必须是 LIFO");
    }
    check(stack_is_empty(&s), "全部 pop 后栈空");
    check(stack_pop(&s, &out) == -1, "空栈再 pop 失败");

    stack_free(&s);
    check(s.data == NULL && s.cap == 0 && s.top == 0, "free 后归零");

    IntStack one;
    check(stack_init(&one, 1) == 0, "cap=1 可以初始化");
    check(stack_push(&one, 7) == 0, "cap=1 push 一个");
    check(stack_push(&one, 8) == -1, "cap=1 再 push 失败");
    check(stack_pop(&one, &out) == 0 && out == 7, "cap=1 pop 出 7");
    stack_free(&one);
}

static void test_stack_random(void)
{
    puts("栈：随机 push/pop vs 模型");
    enum { CAP = 8, STEPS = 20000 };
    int model[CAP];
    size_t mlen = 0;
    IntStack s;
    stack_init(&s, CAP);

    uint32_t seed = 0xdeadbeefu;
    for (int step = 0; step < STEPS; step++) {
        seed = seed * 22695477u + 1u;
        unsigned op = (seed >> 16) % 2u;
        int val = (int)(seed % 1000u);

        if (op == 0) {
            int rc = stack_push(&s, val);
            if (mlen < CAP) {
                if (rc != 0) {
                    g_fail++;
                    printf("  [失败] 第 %d 步 push 应该成功\n", step);
                    break;
                }
                model[mlen++] = val;
            } else if (rc != -1) {
                g_fail++;
                printf("  [失败] 第 %d 步满栈 push 应该失败\n", step);
                break;
            }
        } else {
            int out = -1;
            int rc = stack_pop(&s, &out);
            if (mlen > 0) {
                if (rc != 0 || out != model[mlen - 1]) {
                    g_fail++;
                    printf("  [失败] 第 %d 步 pop 值不对\n", step);
                    break;
                }
                mlen--;
            } else if (rc != -1) {
                g_fail++;
                printf("  [失败] 第 %d 步空栈 pop 应该失败\n", step);
                break;
            }
        }
        if (s.top != mlen) {
            g_fail++;
            printf("  [失败] 第 %d 步 len 不一致\n", step);
            break;
        }
    }
    check(s.top == mlen, "随机操作后 len 一致");
    stack_free(&s);
}

static void test_queue_basic(void)
{
    puts("队列：初始化 / 满 / 空 / FIFO");
    IntQueue q;
    check(queue_init(&q, 0) == -1, "cap=0 的队列初始化失败");
    check(q.data == NULL && q.cap == 0 && q.head == 0 && q.count == 0,
          "失败时字段归零");

    check(queue_init(&q, 3) == 0, "cap=3 初始化成功");
    int out = 999;
    check(queue_pop(&q, &out) == -1, "空队列 pop 失败");
    check(out == 999, "空队列 pop 不改 out");
    check(queue_peek(&q, &out) == -1, "空队列 peek 失败");
    check(out == 999, "空队列 peek 不改 out");

    for (int i = 1; i <= 3; i++) {
        check(queue_push(&q, i) == 0, "入队应该成功");
        check(queue_len(&q) == (size_t)i, "入队后 count 增加");
    }
    check(queue_push(&q, 4) == -1, "满队列 push 失败");
    check(queue_len(&q) == 3, "失败的 push 不改 count");

    check(queue_peek(&q, &out) == 0 && out == 1, "peek 看到队首 1");
    int want[] = { 1, 2, 3 };
    for (int i = 0; i < 3; i++) {
        check(queue_pop(&q, &out) == 0, "出队应该成功");
        check(out == want[i], "出队顺序必须是 FIFO");
        check(queue_len(&q) == (size_t)(2 - i), "出队后 count 减少");
    }
    check(queue_is_empty(&q), "全部出队后为空");
    check(queue_pop(&q, &out) == -1, "空队列再 pop 失败");

    queue_free(&q);
    check(q.data == NULL && q.cap == 0 && q.head == 0 && q.count == 0,
          "free 后归零");

    IntQueue one;
    check(queue_init(&one, 1) == 0, "cap=1 可以初始化");
    for (int i = 0; i < 10; i++) {
        check(queue_push(&one, i) == 0, "cap=1 入队");
        check(queue_pop(&one, &out) == 0 && out == i, "cap=1 出队");
    }
    queue_free(&one);
}

static void test_queue_wrap(void)
{
    puts("队列：环形回绕");
    IntQueue q;
    queue_init(&q, 3);
    int out = 0;

    queue_push(&q, 1);
    queue_push(&q, 2);
    queue_push(&q, 3);
    check(q.count == 3, "队列满");

    check(queue_pop(&q, &out) == 0 && out == 1, "pop 1");
    check(q.head == 1, "head 前移到 1");

    check(queue_push(&q, 4) == 0, "入队 4，tail 回绕到 0");
    check(q.data[0] == 4, "4 应该写在下标 0");

    check(queue_pop(&q, &out) == 0 && out == 2, "pop 2");
    check(queue_push(&q, 5) == 0, "入队 5，tail 到下标 1");
    check(q.data[1] == 5, "5 应该写在下标 1");

    check(queue_pop(&q, &out) == 0 && out == 3, "pop 3");
    check(queue_push(&q, 6) == 0, "入队 6，tail 到下标 2");
    check(q.data[2] == 6, "6 应该写在下标 2");

    int want[] = { 4, 5, 6 };
    for (int i = 0; i < 3; i++) {
        check(queue_pop(&q, &out) == 0 && out == want[i],
              "回绕后仍然 FIFO");
    }
    check(q.count == 0 && q.head == 0, "全部出队后 head 绕回 0");
    queue_free(&q);
}

static void test_queue_random(void)
{
    puts("队列：随机 push/pop vs 模型");
    enum { CAP = 8, STEPS = 20000 };
    int model[CAP];
    size_t mhead = 0, mcount = 0;
    IntQueue q;
    queue_init(&q, CAP);

    uint32_t seed = 0xabcdef01u;
    for (int step = 0; step < STEPS; step++) {
        seed = seed * 1664525u + 1013904223u;
        unsigned op = (seed >> 16) % 2u;
        int val = (int)(seed % 10000u);

        if (op == 0) {
            int rc = queue_push(&q, val);
            if (mcount < CAP) {
                if (rc != 0) {
                    g_fail++;
                    printf("  [失败] 第 %d 步入队应成功\n", step);
                    break;
                }
                model[(mhead + mcount) % CAP] = val;
                mcount++;
            } else if (rc != -1) {
                g_fail++;
                printf("  [失败] 第 %d 步满队入队应失败\n", step);
                break;
            }
        } else {
            int out = -1;
            int rc = queue_pop(&q, &out);
            if (mcount > 0) {
                if (rc != 0 || out != model[mhead]) {
                    g_fail++;
                    printf("  [失败] 第 %d 步出队值不对（期望 %d，实际 %d）\n",
                           step, model[mhead], out);
                    break;
                }
                mhead = (mhead + 1) % CAP;
                mcount--;
            } else if (rc != -1) {
                g_fail++;
                printf("  [失败] 第 %d 步空队出队应失败\n", step);
                break;
            }
        }
        if (q.count != mcount || q.head != mhead) {
            g_fail++;
            printf("  [失败] 第 %d 步 head/count 不一致\n", step);
            break;
        }
    }
    check(q.count == mcount, "随机操作后 count 一致");
    check(q.head == mhead, "随机操作后 head 一致");
    queue_free(&q);
}

static void test_balanced(void)
{
    puts("括号匹配");
    const char *yes[] = {
        "", "()", "[]", "{}", "([]{})", "([{}])", "a(b[c]{d})e",
        "((((((((()))))))))", "(()())", "{[()()]}"
    };
    const char *no[] = {
        "(", ")", "(()", "())", "([)]", "{[}]", "(]", "((()))}",
        "a(b[c]d", "a)b("
    };
    for (size_t i = 0; i < sizeof yes / sizeof yes[0]; i++) {
        check(is_balanced(yes[i]) == 1, "应该判定为平衡");
    }
    for (size_t i = 0; i < sizeof no / sizeof no[0]; i++) {
        check(is_balanced(no[i]) == 0, "应该判定为不平衡");
    }

    /* 深度 1000 的嵌套，栈必须够深 */
    char deep[2001];
    for (int i = 0; i < 1000; i++) {
        deep[i] = '(';
        deep[1000 + i] = ')';
    }
    deep[2000] = '\0';
    check(is_balanced(deep) == 1, "1000 层嵌套应该平衡");
    deep[999] = '[';                 /* 破坏一个左括号 */
    check(is_balanced(deep) == 0, "1000 层嵌套改坏一个应该不平衡");
}

static void test_rpn(void)
{
    puts("后缀表达式");
    int v = 0;
    check(eval_rpn("3 4 +", &v) == 0 && v == 7, "3 4 + = 7");
    check(eval_rpn("5 1 2 + 4 * + 3 -", &v) == 0 && v == 14,
          "5 1 2 + 4 * + 3 - = 14");
    check(eval_rpn("9 3 /", &v) == 0 && v == 3, "9 3 / = 3");
    check(eval_rpn("2 3 4 * +", &v) == 0 && v == 14, "2 3 4 * + = 14");

    check(eval_rpn("3 4 + *", &v) == -1, "操作数不够应该报错");
    check(eval_rpn("1 0 /", &v) == -1, "除以 0 应该报错");
    check(eval_rpn("", &v) == -1, "空表达式应该报错");
    check(eval_rpn("1 2", &v) == -1, "剩两个操作数应该报错");
    check(eval_rpn("1 a +", &v) == -1, "非法字符应该报错");
}

int main(void)
{
    puts("========== 栈与队列测试台 ==========");
    test_stack_basic();
    test_stack_random();
    test_queue_basic();
    test_queue_wrap();
    test_queue_random();
    test_balanced();
    test_rpn();

    printf("\n__RESULT__ pass=%d fail=%d\n", g_pass, g_fail);
    return g_fail ? 1 : 0;
}
