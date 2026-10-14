/* ============================================================
 * 示例 1 · 函数指针与回调（callback）
 *
 * 编译：gcc -O2 -Wall -Wextra -o 01_callback 01_callback.c
 * 运行：./01_callback
 * ============================================================ */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* ------------------------------------------------------------
 * 第 1 层：先有"函数"
 *
 * 你到现在为止写的代码几乎都在 main 里。函数就是把一段逻辑起个名字拎出来，
 * 谁想用就按名字叫它一声（调用）。写法：
 *
 *     返回值类型  函数名(参数类型 参数名, ...) { 函数体; return 结果; }
 *
 * 你现在已经天天在调用别人写的函数了（printf / fgets / malloc），
 * 只是自己定义函数还是头一回。
 * ------------------------------------------------------------ */
static int add(int a, int b) { return a + b; }
static int mul(int a, int b) { return a * b; }

/* ------------------------------------------------------------
 * 第 2 层：函数也有地址
 *
 * 函数编译好之后放在代码段，它在内存里有一个地址；
 * 函数名单独使用时，代表的就是这个地址。
 * （和"数组名当指针用"是同一个套路：名字退化成地址。）
 * ------------------------------------------------------------ */

/* ------------------------------------------------------------
 * 第 3 层：把函数当作参数传 —— 这就是"回调"
 *
 *     int (*op)(int, int)
 *     读作：op 是一个指针，指向"收两个 int、返回 int"的函数。
 *          ↑ 这对括号不能省，省了就变味：
 *     int *op(int, int)   这是"返回 int* 的函数"，完全是两种东西。
 *
 * typedef 只是给这个类型起个短名字，方便反复使用：
 * ------------------------------------------------------------ */
typedef int (*BinOp)(int, int);

/* apply 根本不知道 op 是谁、要干什么。
 * 它只负责"拿两个数，把 op 叫过来算一下"，具体算什么由调用者决定。
 * 这种"你搭框架、我填行为"的分工，就是回调的全部价值。 */
static int apply(int a, int b, BinOp op) {
    return op(a, b);            /* op 指向谁，这里就调用谁 */
}

/* ------------------------------------------------------------
 * 回调最有用的地方：把"算法"和"比较规则"分开
 * 标准库的 qsort（快速排序）就是靠回调活着的
 * ------------------------------------------------------------ */
static int cmp_int_asc(const void *a, const void *b) {
    int x = *(const int *)a;
    int y = *(const int *)b;
    return (x > y) - (x < y);   /* 负数=前者排前面；正数=后者排前面；0=相等 */
    /* 为什么不写 return x - y ？
     * x、y 都是 int，相减可能溢出（有符号溢出是未定义行为），
     * 结果被截断后顺序就错了 —— 这是排序比较器的经典坑。 */
}

static int cmp_int_desc(const void *a, const void *b) {
    return cmp_int_asc(b, a);   /* 反着调就是降序：复用，不重复写 */
}

/* ------------------------------------------------------------
 * 回调的第二个常见场景：把"对每个元素做什么"外置
 * 下面这段就是把 Day1/Test1 的 "a→* 、b→#" 改写成了回调版本
 * ------------------------------------------------------------ */
static void for_each_char(char *s, char (*rule)(char)) {
    for (size_t i = 0; s[i] != '\0'; i++) {
        s[i] = rule(s[i]);      /* 循环只有一份，行为完全由 rule 决定 */
    }
}

static char rule_ab(char c) {   /* 规则 1：Day1 那张替换表 */
    if (c == 'a') return '*';
    if (c == 'b') return '#';
    return c;
}

static char rule_upper(char c) {    /* 规则 2：转大写，和上面毫无关系 */
    if (c >= 'a' && c <= 'z') return (char)(c - 'a' + 'A');
    return c;
}

static void print_int_array(const char *tag, const int *a, size_t n) {
    printf("%s", tag);
    for (size_t i = 0; i < n; i++) printf("%d ", a[i]);
    printf("\n");
}

int main(void) {
    puts("=== 1. 函数指针就是一个变量，里面存的是函数的地址 ===");
    int (*fp)(int, int) = add;      /* 初始化：让 fp 指向 add */
    printf("fp = add  ->  fp(3, 4) = %d\n", fp(3, 4));
    fp = mul;                       /* 指哪儿打哪儿：重新指向 mul */
    printf("fp = mul  ->  fp(3, 4) = %d\n", fp(3, 4));
    printf("fp 现在存的地址 = %p\n", (void *)(size_t)fp);

    puts("\n=== 2. 把函数当参数传（回调）===");
    printf("apply(3, 4, add) = %d\n", apply(3, 4, add));
    printf("apply(3, 4, mul) = %d\n", apply(3, 4, mul));
    /* apply 这个函数一个字都没改，结果却完全不同 —— 行为是"传"进去的 */

    puts("\n=== 3. 排序：规则由回调提供 ===");
    int nums[] = { 42, 7, 19, -3, 88, 7, 0 };
    size_t n = sizeof nums / sizeof nums[0];
    print_int_array("原始：", nums, n);
    qsort(nums, n, sizeof nums[0], cmp_int_asc);
    print_int_array("升序：", nums, n);
    qsort(nums, n, sizeof nums[0], cmp_int_desc);
    print_int_array("降序：", nums, n);

    puts("\n=== 4. 回调 + 字符串：一套循环，多种规则 ===");
    char s1[] = "aabbcc";
    for_each_char(s1, rule_ab);
    printf("rule_ab      aabbcc -> %s\n", s1);

    char s2[] = "aabbcc";
    for_each_char(s2, rule_upper);
    printf("rule_upper   aabbcc -> %s\n", s2);

    puts("\n=== 5. 回调可以是 NULL：调用前先检查 ===");
    BinOp op = NULL;
    if (op == NULL) {
        printf("op 是 NULL，跳过调用。\n");
        /* 要是直接写 op(1, 2)，就是往地址 0 跳 —— 立刻段错误（Segmentation fault）。
         * 回调参数是"别人给你的"，别人可能传 NULL，所以检查不是多余的。 */
    }

    return 0;
}
