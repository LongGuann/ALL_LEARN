/* ============================================================
 * 示例 4 · 递归
 *
 * 编译：gcc -O2 -Wall -Wextra -o 04_recursion 04_recursion.c
 * 运行：./04_recursion            正常演示
 *       ./04_recursion blow       故意把栈撑爆，看段错误（Segmentation fault）
 * ============================================================ */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* ------------------------------------------------------------
 * 递归三要素 —— 缺一个就出问题的三件事
 *
 *   ① 出口（基准情形）：什么时候停，不再往下递归。
 *       忘写出口 = 无限递归 = 栈被撑爆 = 段错误。
 *   ② 每次递归问题必须变小：不然出口永远到不了。
 *   ③ 自己调用自己，并相信「小一号的问题已经解决了」。
 *
 * 第三点最重要：写递归时不要在脑子里把每一层都展开，
 * 只需要问自己两句话：「最简单的情况对不对？」
 *                 「小一号的问题解决了，我这个大一号的能不能解决？」
 * ------------------------------------------------------------ */
static long sum_digits(long n) {
    if (n < 0) n = -n;                      /* 顺手把负数问题处理掉 */
    if (n < 10) return n;                   /* ① 出口：只剩一位了 */
    return n % 10 + sum_digits(n / 10);     /* ② 取最后一位 + 剩下部分（变小了） */
}

/* ------------------------------------------------------------
 * 递归最漂亮的地方：把"顺序"交给调用栈
 *
 * Day1/Test3 那个"倒序字符串"，当时你是用两个下标从两头往中间换的。
 * 递归版本一句话就能说清：先把后面的打完，再打自己。
 *
 * 关键在于 putchar 写在递归调用的**后面** —— 它会等到所有递归都返回之后才执行，
 * 于是打印顺序天然是倒的。写前面就是正序。
 * ------------------------------------------------------------ */
static void print_reverse(const char *s) {
    if (*s == '\0') return;             /* 出口：到字符串结尾了 */
    print_reverse(s + 1);               /* 先处理剩下的（更小的问题） */
    putchar(*s);                        /* 等它们都处理完，再打印我这一个 */
}

static void print_forward(const char *s) {
    if (*s == '\0') return;
    putchar(*s);                        /* 位置换到递归前面，就变成正序了 */
    print_forward(s + 1);
}

/* ------------------------------------------------------------
 * 递归的代价：重复计算
 * 斐波那契的朴素递归，fib(n) 会算出两棵几乎一样的子树，
 * 调用次数随 n 指数爆炸。用计数器把它露出来。
 * ------------------------------------------------------------ */
static unsigned long g_fib_calls = 0;

static unsigned long fib_naive(int n) {
    g_fib_calls++;
    if (n < 2) return (unsigned long)n;
    return fib_naive(n - 1) + fib_naive(n - 2);
}

/* 记忆化（memoization）：算过就存起来，下次直接取。
 * 存的地方用 static 数组 —— 正好用上第 3 篇的 static。 */
static unsigned long g_fib_computes = 0;

static unsigned long fib_memo(int n) {
    static unsigned long memo[64];      /* static：函数返回后它还在，可以当缓存 */
    if (n >= 64) return 0;              /* 越界保护，超过缓存范围就不算 */
    if (n < 2) return (unsigned long)n;
    if (memo[n] != 0) return memo[n];   /* 算过了，直接给 —— 这里不再递归 */
    g_fib_computes++;
    memo[n] = fib_memo(n - 1) + fib_memo(n - 2);
    return memo[n];
}

/* ------------------------------------------------------------
 * 尾递归：如果递归调用是函数里"最后一件事"，回来之后没别的活要干，
 * 编译器就能把它改写成循环（GCC 在 -O2 下默认开启），栈帧不必留着。
 * 对比：sum_rec 回来之后还要做加法，栈帧必须留 → 深度一大就爆栈。
 * ------------------------------------------------------------ */
static long sum_rec(long n) {
    return n <= 0 ? 0 : n + sum_rec(n - 1);   /* 不是尾调用：回来还要 +n */
}

static long sum_rec_tail(long n, long acc) {
    return n <= 0 ? acc : sum_rec_tail(n - 1, acc + n);   /* 尾调用：最后一件事就是递归 */
}

static long sum_loop(long n) {
    long s = 0;
    for (long i = 1; i <= n; i++) s += i;
    return s;
}

/* 深递归用的靶子。
 *
 * 为什么要写得这么绕？因为最朴素的写法会被编译器「看穿」：
 *
 *     static long deep(long n) { return n == 0 ? 0 : 1 + deep(n - 1); }
 *
 * -O2 下 GCC 能把它整个改写成循环，于是栈根本不涨 ——
 * 你写的是递归，跑起来却永远爆不了栈（这个优化本身也值得知道）。
 *
 * 下面这版故意让每一层真的占 4 KB 栈、并且回来之后还要读本层的数据，
 * 编译器就没法再把栈帧省掉了。 */
static long deep(long n) {
    volatile char pad[4096];            /* volatile：这 4 KB 谁也别想省掉 */
    pad[0] = (char)n;
    if (n == 0) return pad[0];
    long sub = deep(n - 1);
    return sub + pad[0];                /* 回来之后还要读这一层的 pad，栈帧必须留着 */
}

int main(int argc, char *argv[]) {
    if (argc > 1 && strcmp(argv[1], "blow") == 0) {
        puts("=== 故意爆栈：deep(200000) ===");
        puts("deep() 每层递归要留 4 KB 栈帧，而栈默认只有 8 MB 左右（能撑约 2000 层）。");
        puts("深度一过界就撞上栈的边界 —— 然后就是段错误（Segmentation fault）。");
        printf("现在调用 deep(200000) ...\n");
        fflush(stdout);
        printf("结果 %ld …… 如果这行没打印出来，说明已经崩了\n", deep(200000));
        puts("（能走到这里说明这台机器的栈比预期大，或者编译器做了手脚）");
        return 0;
    }

    puts("=== 1. 数位求和：sum_digits(1234) ===");
    printf("   sum_digits(1234) = %ld\n", sum_digits(1234));
    printf("   sum_digits(-5678) = %ld\n", sum_digits(-5678));

    puts("\n=== 2. 倒序打印（Day1/Test3 的递归版）===");
    printf("   正序：");
    print_forward("abcde");
    printf("\n   倒序：");
    print_reverse("abcde");
    puts("\n   ↑ 唯一区别是 putchar 写在递归调用的前面还是后面");

    puts("\n=== 3. 递归的代价：fib(30) 的调用次数 ===");
    g_fib_calls = 0;
    unsigned long v1 = fib_naive(30);
    printf("   朴素递归  fib(30) = %lu，一共调用了 %lu 次\n", v1, g_fib_calls);

    unsigned long v2 = fib_memo(30);
    printf("   记忆化版  fib(30) = %lu，真正计算了 %lu 次\n", v2, g_fib_computes);
    puts("   同样的答案，一个调用上百万次，一个只算了几十次。");
    puts("   递归本身不慢，慢的是「同一件事算了很多遍」—— 这是递归最常见的性能病。");

    puts("\n=== 4. 尾递归 vs 非尾递归（n = 100000）===");
    long n = 100000;
    printf("   普通循环    sum_loop(%ld)     = %ld\n", n, sum_loop(n));
    printf("   非尾递归    sum_rec(%ld)      = %ld   （回来还要 +n，栈帧留着）\n",
           n, sum_rec(n));
    printf("   尾递归      sum_rec_tail(%ld) = %ld   （-O2 下被改写成循环）\n",
           n, sum_rec_tail(n, 0));
    puts("   同样是「自己调用自己」，尾递归那份在 -O2 下和循环一样省栈。");

    puts("\n=== 5. 什么时候该用递归 ===");
    puts("   适合：问题天然可以拆成「同样形状但更小的子问题」——");
    puts("         树/链表的遍历、二分查找、快排、迷宫回溯、目录递归扫描。");
    puts("   不适合：能用循环直说的事（求和、找最大值），");
    puts("           以及深度不可控的输入（比如用户能给你 100 万字符）。");
    puts("   想看深度失控是什么样：./04_recursion blow");

    return 0;
}
