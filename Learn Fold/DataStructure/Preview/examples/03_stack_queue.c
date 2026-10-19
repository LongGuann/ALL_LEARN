/* ============================================================
 * 03 · 栈与队列示例
 *
 * 编译运行：
 *   gcc -std=c11 -O2 -Wall -Wextra -Wpedantic -o 03_stack_queue 03_stack_queue.c
 *   ./03_stack_queue
 *
 * 两种结构都基于数组，但限制不同：
 *   栈：只在 top 一端进出（LIFO）
 *   队列：head 出、tail 进（FIFO），用环形缓冲区复用空间
 *
 * 看完这个示例，你应该能回答：
 *   - 栈的 top 表示"元素个数"还是"下一个空位"？
 *   - 环形队列的 head/count 怎么配合？为什么不用留一个空位？
 *   - 队列满了和空了，判断条件有什么不同？
 *   - 为什么队列的 head 到末尾后要回到 0？
 * ============================================================ */
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* ============================================================
 * 栈
 * ============================================================ */

typedef struct {
    int *data;
    size_t cap;
    size_t top;          /* 元素个数；下一个可写位置是 data[top] */
} IntStack;

int stack_init(IntStack *s, size_t cap)
{
    s->data = NULL;
    s->cap = 0;
    s->top = 0;
    if (cap == 0 || cap > SIZE_MAX / sizeof *s->data) {
        return -1;
    }
    int *p = malloc(cap * sizeof *p);
    if (!p) {
        return -1;
    }
    s->data = p;
    s->cap = cap;
    return 0;
}

void stack_free(IntStack *s)
{
    free(s->data);
    s->data = NULL;
    s->cap = 0;
    s->top = 0;
}

int stack_push(IntStack *s, int value)
{
    if (s->top == s->cap) {
        return -1;                 /* 满 */
    }
    s->data[s->top++] = value;
    return 0;
}

int stack_pop(IntStack *s, int *out)
{
    if (s->top == 0) {
        return -1;                 /* 空 */
    }
    *out = s->data[--s->top];      /* 先减 top，再取 */
    return 0;
}

int stack_peek(const IntStack *s, int *out)
{
    if (s->top == 0) {
        return -1;
    }
    *out = s->data[s->top - 1];
    return 0;
}

size_t stack_len(const IntStack *s)
{
    return s->top;
}

int stack_is_empty(const IntStack *s)
{
    return s->top == 0;
}

/* ============================================================
 * 环形队列
 *
 * head  ：队首元素在 data 里的下标
 * count ：当前元素个数
 * 入队位置 = (head + count) % cap
 * 出队后   head = (head + 1) % cap
 *
 * 因为单独存了 count，"满"和"空"不会混淆，
 * 不需要故意留一个空位。
 * ============================================================ */

typedef struct {
    int *data;
    size_t cap;
    size_t head;
    size_t count;
} IntQueue;

int queue_init(IntQueue *q, size_t cap)
{
    q->data = NULL;
    q->cap = 0;
    q->head = 0;
    q->count = 0;
    if (cap == 0 || cap > SIZE_MAX / sizeof *q->data) {
        return -1;
    }
    int *p = calloc(cap, sizeof *p);   /* calloc：把数组清零，方便看环形轨迹 */
    if (!p) {
        return -1;
    }
    q->data = p;
    q->cap = cap;
    return 0;
}

void queue_free(IntQueue *q)
{
    free(q->data);
    q->data = NULL;
    q->cap = 0;
    q->head = 0;
    q->count = 0;
}

int queue_push(IntQueue *q, int value)
{
    if (q->count == q->cap) {
        return -1;                 /* 满 */
    }
    size_t tail = (q->head + q->count) % q->cap;
    q->data[tail] = value;
    q->count++;
    return 0;
}

int queue_pop(IntQueue *q, int *out)
{
    if (q->count == 0) {
        return -1;                 /* 空 */
    }
    *out = q->data[q->head];
    q->head = (q->head + 1) % q->cap;
    q->count--;
    return 0;
}

int queue_peek(const IntQueue *q, int *out)
{
    if (q->count == 0) {
        return -1;
    }
    *out = q->data[q->head];
    return 0;
}

size_t queue_len(const IntQueue *q)
{
    return q->count;
}

int queue_is_empty(const IntQueue *q)
{
    return q->count == 0;
}

/* ============================================================
 * 栈的应用：括号匹配
 *
 * 遇到左括号就入栈；遇到右括号就看栈顶是不是对应的左括号。
 * 最后栈必须为空。
 * ============================================================ */

int is_balanced(const char *s)
{
    size_t n = strlen(s);
    IntStack st;
    if (stack_init(&st, n ? n : 1) != 0) {
        return 0;
    }

    int ok = 1;
    for (size_t i = 0; s[i]; i++) {
        char c = s[i];
        if (c == '(' || c == '[' || c == '{') {
            if (stack_push(&st, c) != 0) {
                ok = 0;
                break;
            }
        } else if (c == ')' || c == ']' || c == '}') {
            int top = 0;
            if (stack_pop(&st, &top) != 0) {
                ok = 0;
                break;             /* 右括号多了 */
            }
            if ((c == ')' && top != '(') ||
                (c == ']' && top != '[') ||
                (c == '}' && top != '{')) {
                ok = 0;
                break;             /* 类型不匹配 */
            }
        }
        /* 其它字符忽略 */
    }
    if (ok && !stack_is_empty(&st)) {
        ok = 0;                    /* 左括号多了 */
    }
    stack_free(&st);
    return ok;
}

/* 栈的应用：后缀表达式求值（简单版，只支持个位数字和 + - * /） */
int eval_rpn(const char *expr, int *out)
{
    IntStack st;
    if (stack_init(&st, strlen(expr) + 1) != 0) {
        return -1;
    }
    int ok = 1;
    for (size_t i = 0; expr[i] && ok; i++) {
        char c = expr[i];
        if (c == ' ') {
            continue;
        }
        if (c >= '0' && c <= '9') {
            if (stack_push(&st, c - '0') != 0) {
                ok = 0;
            }
        } else if (c == '+' || c == '-' || c == '*' || c == '/') {
            int b = 0, a = 0;
            if (stack_pop(&st, &b) != 0 || stack_pop(&st, &a) != 0) {
                ok = 0;
                break;
            }
            int r = 0;
            if (c == '+') r = a + b;
            if (c == '-') r = a - b;
            if (c == '*') r = a * b;
            if (c == '/') {
                if (b == 0) {
                    ok = 0;
                    break;
                }
                r = a / b;
            }
            if (stack_push(&st, r) != 0) {
                ok = 0;
            }
        } else {
            ok = 0;
        }
    }
    if (ok && stack_len(&st) == 1) {
        stack_pop(&st, out);
    } else {
        ok = 0;
    }
    stack_free(&st);
    return ok ? 0 : -1;
}

/* ============================================================
 * 打印辅助
 * ============================================================ */

void stack_print(const char *tag, const IntStack *s)
{
    printf("%-22s top=%zu 从栈底到栈顶 [", tag, s->top);
    for (size_t i = 0; i < s->top; i++) {
        printf("%s%d", i ? ", " : "", s->data[i]);
    }
    puts("]");
}

void queue_print(const char *tag, const IntQueue *q)
{
    printf("%-22s head=%zu count=%zu FIFO[", tag, q->head, q->count);
    for (size_t i = 0; i < q->count; i++) {
        printf("%s%d", i ? ", " : "", q->data[(q->head + i) % q->cap]);
    }
    printf("]  数组[");
    for (size_t i = 0; i < q->cap; i++) {
        printf("%s%d", i ? ", " : "", q->data[i]);
    }
    puts("]");
}

#ifndef DS_NO_MAIN
int main(void)
{
    puts("========== 1. 栈：LIFO ==========");
    IntStack s;
    if (stack_init(&s, 4) != 0) {
        puts("初始化失败");
        return 1;
    }
    stack_print("空栈", &s);
    for (int i = 1; i <= 4; i++) {
        printf("push(%d) = %d\n", i, stack_push(&s, i));
        stack_print("push 之后", &s);
    }
    printf("再 push(5) = %d（栈满）\n", stack_push(&s, 5));

    int out = -1;
    int peek_rc = stack_peek(&s, &out);
    printf("peek = %d（返回 %d）\n", out, peek_rc);
    while (!stack_is_empty(&s)) {
        stack_pop(&s, &out);
        printf("pop -> %d；剩余 %zu 个\n", out, stack_len(&s));
    }
    printf("空栈 pop = %d（失败）\n", stack_pop(&s, &out));
    stack_free(&s);

    puts("\n========== 2. 队列：FIFO 与环形回绕 ==========");
    IntQueue q;
    if (queue_init(&q, 3) != 0) {
        puts("初始化失败");
        return 1;
    }
    queue_print("空队列", &q);

    puts("\n连续入队 1,2,3（容量 3，会满）：");
    for (int i = 1; i <= 3; i++) {
        printf("  push(%d) = %d\n", i, queue_push(&q, i));
        queue_print("  队列", &q);
    }
    printf("  再 push(4) = %d（满）\n", queue_push(&q, 4));

    puts("\n出队一个，再入队 4（tail 回绕到下标 0）：");
    queue_pop(&q, &out);
    printf("  pop -> %d\n", out);
    queue_print("  队列", &q);
    printf("  push(4) = %d\n", queue_push(&q, 4));
    queue_print("  队列", &q);

    puts("\n再出队一个，入队 5（tail 继续绕）：");
    queue_pop(&q, &out);
    printf("  pop -> %d\n", out);
    printf("  push(5) = %d\n", queue_push(&q, 5));
    queue_print("  队列", &q);

    puts("\n把剩下的按 FIFO 全部出队：");
    while (!queue_is_empty(&q)) {
        queue_pop(&q, &out);
        printf("  pop -> %d\n", out);
    }
    printf("  空队列 pop = %d（失败）\n", queue_pop(&q, &out));

    puts("\n观察：数组里的物理位置是 [4,5,3] 这类顺序，");
    puts("但按 head 和 count 读出来，逻辑顺序始终是 FIFO。");
    queue_free(&q);

    puts("\n========== 3. 栈的应用：括号匹配 ==========");
    const char *tests[] = {
        "", "()", "([]{})", "([{}])", "([)]", "(()", "())", "a(b[c]{d})e",
        "((((((((()))))))))"
    };
    for (size_t i = 0; i < sizeof tests / sizeof tests[0]; i++) {
        printf("  %-18s -> %s\n", tests[i][0] ? tests[i] : "(空串)",
               is_balanced(tests[i]) ? "平衡" : "不平衡");
    }

    puts("\n========== 4. 栈的应用：后缀表达式 ==========");
    const char *exprs[] = { "3 4 +", "5 1 2 + 4 * + 3 -", "3 4 + *", "1 0 /" };
    for (size_t i = 0; i < sizeof exprs / sizeof exprs[0]; i++) {
        int v = 0;
        int rc = eval_rpn(exprs[i], &v);
        printf("  %-22s -> %s", exprs[i], rc == 0 ? "结果 " : "错误");
        if (rc == 0) {
            printf("%d\n", v);
        } else {
            putchar('\n');
        }
    }

    return 0;
}
#endif /* DS_NO_MAIN */
