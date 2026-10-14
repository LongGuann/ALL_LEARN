/* ============================================================
 * 示例 3 · static：一个关键字，三种互相独立的意思
 *
 * 编译：gcc -O2 -Wall -Wextra -o 03_static 03_static.c
 * 运行：./03_static
 * ============================================================ */
#include <stdio.h>

/* ------------------------------------------------------------
 * 用法 A：static 全局变量 —— "只有本文件看得见我"
 *
 * 普通全局变量是"外部链接"：别的 .c 文件里写一句 extern int g_call_count;
 * 就能用你这一份；两个文件都定义了同名全局变量还会在链接时撞车。
 * 加上 static 就变成"内部链接"，名字只在本文件里有效，
 * 别的文件就算也叫 g_call_count，各是各的，谁也不撞谁。
 * ------------------------------------------------------------ */
static int g_call_count = 0;

/* 用法 B：static 函数 —— 同上，只是用在函数身上 */
static void note_call(void) { g_call_count++; }

/* ------------------------------------------------------------
 * 用法 C：static 局部变量 —— "函数返回后我还活着"
 *
 * 普通局部变量住在栈上，函数一返回就销毁，下次进来是全新的（值不确定）。
 * static 局部变量搬到了数据段，程序启动时分配，活到程序结束；
 * 于是在两次调用之间它还记得上一次的值。
 *
 * 另外：static 变量（不管是全局还是局部）默认初始化为 0，
 *       而普通局部变量的初值是"不确定"的。
 * ------------------------------------------------------------ */
static int next_ticket(void) {
    static int counter;         /* 不写初值也没关系：static 变量默认清零 */
    counter++;
    return counter;
}

/* 用来看清"住在哪儿"：普通局部 vs static 局部 */
static void show_addresses(void) {
    int normal_local = 0;
    static int static_local = 0;
    printf("   普通局部变量 &normal_local = %p   （栈上，函数一返回就不作数）\n",
           (void *)&normal_local);
    printf("   static 局部量 &static_local = %p   （数据段，永远是这一个）\n",
           (void *)&static_local);
}

/* ------------------------------------------------------------
 * 陷阱：static 局部变量是"全程序共享"的一份状态
 *
 * 下面这个函数本意是"给一个账户记账"，但 total 只有一份，
 * 于是两个账户会互相污染 —— 这类 bug 特别隐蔽：
 * 单独测总是对的，一旦有第二个调用方就错。
 * （多线程环境下还会有数据竞争，那是后话。）
 * ------------------------------------------------------------ */
static int accumulate(int x) {
    static int total = 0;       /* 全程序只有一个 total */
    total += x;
    return total;
}

int main(void) {
    puts("=== 1. static 局部变量：跨调用保持 ===");
    for (int i = 0; i < 3; i++) {
        printf("   第 %d 次 next_ticket() = %d\n", i + 1, next_ticket());
    }
    puts("   普通局部变量每次都会重新来一遍，这里却记住了上次的值。");

    puts("\n=== 2. 它住在哪儿：地址会告诉你 ===");
    show_addresses();
    show_addresses();
    puts("   两次调用里 static_local 的地址完全相同，且离栈很远；");

    puts("\n=== 3. 陷阱：一份状态被两个使用者共享 ===");
    printf("   账户 A 存 100 -> 余额 %d\n", accumulate(100));
    printf("   账户 B 存 50  -> 余额 %d   <-- 本意是 50！把 A 的 100 也算进来了\n",
           accumulate(50));
    printf("   账户 A 再存 30 -> 余额 %d  <-- 本意是 130\n", accumulate(30));
    puts("   想让两个账户各算各的，正确做法是把状态拿出来当参数传，");
    puts("   或者用结构体装起来 —— 这正是第 5 篇结构体要解决的事。");

    puts("\n=== 4. static 全局/函数：别的文件看不见 ===");
    note_call();
    note_call();
    printf("   本文件内的 g_call_count = %d（只有本文件能叫这个名字）\n", g_call_count);
    puts("   你现在的程序都只有一个 .c 文件，感觉不到区别；");
    puts("   等拆成多个 .c 一起编译时，static 就是「不污染全局命名空间」的护栏。");

    return 0;
}
