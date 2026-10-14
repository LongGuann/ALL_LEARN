/* ============================================================
 * 示例 5 · 结构体初步
 *
 * 编译：gcc -O2 -Wall -Wextra -o 05_struct 05_struct.c
 * 运行：./05_struct
 * ============================================================ */
#include <stdio.h>
#include <stddef.h>     /* offsetof */
#include <stdlib.h>
#include <string.h>

/* ------------------------------------------------------------
 * ① 最基本的声明。注意末尾这个分号 —— 忘了它是初学者第一大坑，
 *    gcc 会在下一行报一个看起来毫不相关的错。
 * ------------------------------------------------------------ */
struct Point { int x; int y; };

/* ② typedef：起个别名。有了它后面就能直接写 Point，不用每次写 struct Point */
typedef struct Point Point;

/* ③ 匿名结构体 + typedef：只用别名、不打算写 struct 关键字时的省事写法 */
typedef struct {
    char name[16];
    int  score;
} Student;

/* ------------------------------------------------------------
 * ④ 结构体的真正价值：把"本就该一起走的散参数"打包成一个东西
 *
 * 这三个成员描述的是同一件事（一个字符串缓冲区），
 * 拆成三个参数到处传，迟早有人把 len 和 cap 的顺序传反 ——
 * 而且编译器不会拦你（两个都是 size_t，类型一模一样）。
 * ------------------------------------------------------------ */
typedef struct {
    char  *data;    /* 缓冲区首地址 */
    size_t len;     /* 当前装了多少字符 */
    size_t cap;     /* 一共申请了多大 */
} StrBuf;

/* ---------- 内存布局：为什么 sizeof 不等于成员之和 ---------- */
struct PadA { char c1; int i; char c2; };   /* 成员求和 6 字节，实际却更大 */
struct PadB { int i; char c1; char c2; };   /* 换一下顺序就省了 4 字节 */

/* ---------------------- 传值 vs 传指针 ---------------------- */
/* 传结构体（值）：函数里拿到的是**一份拷贝**，怎么改都不影响外面 */
static void move_by_value(Point p, int dx, int dy) {
    p.x += dx;
    p.y += dy;
    printf("      函数内部（拷贝）：x=%d y=%d\n", p.x, p.y);
}

/* 传结构体指针：函数里改的是**外面那一个** */
static void move_by_pointer(Point *p, int dx, int dy) {
    p->x += dx;         /*  p->x  等价于  (*p).x  */
    p->y += dy;
}

/* ---------------------- 结构体 + 回调 ---------------------- */
static int cmp_student_by_score_desc(const void *a, const void *b) {
    const Student *x = a;               /* void* 要先转回真实类型 */
    const Student *y = b;
    return (y->score > x->score) - (y->score < x->score);   /* 分高的排前面 */
}

/* ---------------------- 结构体 + 指针：缓冲区三件套 ---------------------- */
#define BUF_OK   0
#define BUF_FAIL 1

static int buf_init(StrBuf *b, size_t cap) {
    b->data = malloc(cap);
    if (b->data == NULL) return BUF_FAIL;
    b->len = 0;
    b->cap = cap;
    b->data[0] = '\0';
    return BUF_OK;
}

static void buf_free(StrBuf *b) {
    free(b->data);                      /* 先释放它指向的堆内存 */
    b->data = NULL;                     /* 再把指针清掉，防止误用（悬空指针） */
    b->len = 0;
    b->cap = 0;
}

static int buf_push(StrBuf *b, char c) {
    if (b->len + 1 >= b->cap) {         /* 留一个位置给结尾的 '\0' */
        size_t ncap = b->cap * 2;
        char *nb = realloc(b->data, ncap);  /* 先把返回值接住 */
        if (nb == NULL) return BUF_FAIL;    /* 失败时 b->data 依然有效，能安全退出 */
        b->data = nb;
        b->cap  = ncap;
        printf("      （扩容：%zu -> %zu）\n", ncap / 2, ncap);
    }
    b->data[b->len++] = c;
    b->data[b->len]   = '\0';
    return BUF_OK;
}

int main(void) {
    puts("=== 1. 声明、初始化、访问 ===");
    struct Point a = { 1, 2 };                  /* 按成员顺序初始化 */
    Point b = { .y = 20, .x = 10 };             /* 指名初始化：顺序随便、可读性更好 */
    Point origin = { 0 };                       /* 只给第一个，剩下的自动是 0 */
    printf("   a = {%d, %d}   b = {%d, %d}   origin = {%d, %d}\n",
           a.x, a.y, b.x, b.y, origin.x, origin.y);

    puts("\n=== 2. 结构体在内存里长什么样 ===");
    printf("   sizeof(struct PadA) = %zu\n", sizeof(struct PadA));
    printf("      c1 的偏移 %zu，i 的偏移 %zu，c2 的偏移 %zu\n",
           offsetof(struct PadA, c1), offsetof(struct PadA, i), offsetof(struct PadA, c2));
    printf("   sizeof(struct PadB) = %zu\n", sizeof(struct PadB));
    printf("      i 的偏移 %zu，c1 的偏移 %zu，c2 的偏移 %zu\n",
           offsetof(struct PadB, i), offsetof(struct PadB, c1), offsetof(struct PadB, c2));
    puts("   PadA 明明只有 1+4+1=6 字节，却占了 12 字节 —— 中间被填充（padding）了。");
    puts("   原因是 int 要放在 4 的倍数地址上，编译器只能塞空位（内存对齐）。");
    puts("   同样的成员换个顺序，PadB 只要 8 字节。现在只要记住结论：");
    puts("   结构体大小 >= 成员之和，别拿成员之和当它的大小去算内存。");

    puts("\n=== 3. 点号还是箭头 ===");
    Point p = { 5, 5 };
    Point *pp = &p;
    printf("   有结构体本身：p.x        = %d\n", p.x);
    printf("   只有指针的话：pp->x      = %d   （等价于 (*pp).x）\n", pp->x);
    puts("   一句话：手里是结构体就用「.」，手里是指针就用「->」。");

    puts("\n=== 4. 传值 vs 传指针（本节最重要的一条）===");
    move_by_value(p, 100, 100);
    printf("   调用方这里：x=%d y=%d  <- 没变，函数改的是拷贝\n", p.x, p.y);
    move_by_pointer(&p, 100, 100);
    printf("   调用方这里：x=%d y=%d  <- 变了，函数改的就是这一个\n", p.x, p.y);
    puts("   想让函数改你的结构体，就传地址（&p），参数收指针（Point *）。");

    puts("\n=== 5. 结构体赋值 = 整块拷贝（和数组不一样）===");
    Student s1 = { .name = "小明", .score = 90 };
    Student s2 = s1;                    /* 连 name 数组里的内容也一起复制了 */
    s2.score = 60;
    printf("   s1 = {%s, %d}\n", s1.name, s1.score);
    printf("   s2 = {%s, %d}   <- 改 s2 不影响 s1\n", s2.name, s2.score);

    int arr1[3] = { 1, 2, 3 };
    int *arr2 = arr1;                   /* 数组做不到"拷贝"这件事 */
    arr2[0] = 99;
    printf("   对比数组：arr2 = arr1 只是指向同一块，改 arr2[0]=99 后 arr1[0]=%d\n", arr1[0]);
    puts("   数组名不能赋值，只能退化成指针；结构体可以整体赋值，是实打实的一份新数据。");

    puts("\n=== 6. 结构体数组 + 回调排序 ===");
    Student cls[] = {
        { .name = "小红", .score = 88 },
        { .name = "小刚", .score = 95 },
        { .name = "小美", .score = 72 },
    };
    size_t n = sizeof cls / sizeof cls[0];
    qsort(cls, n, sizeof cls[0], cmp_student_by_score_desc);
    for (size_t i = 0; i < n; i++) {
        printf("   %zu. %-6s %d\n", i + 1, cls[i].name, cls[i].score);
    }
    puts("   排序规则还是回调，只不过这次比较的是结构体成员。");

    puts("\n=== 7. 结构体 + 指针：把 Day2 练习3 的缓冲区打包 ===");
    StrBuf buf;
    if (buf_init(&buf, 8) != BUF_OK) {
        fputs("   内存申请失败\n", stderr);
        return 1;
    }
    const char *text = "Hello, struct!";
    printf("   往里塞 \"%s\"：\n", text);
    for (size_t i = 0; text[i] != '\0'; i++) {
        if (buf_push(&buf, text[i]) != BUF_OK) {
            fputs("   扩容失败\n", stderr);
            buf_free(&buf);
            return 1;
        }
    }
    printf("   结果：\"%s\"  len=%zu  cap=%zu\n", buf.data, buf.len, buf.cap);
    puts("   data / len / cap 三件套永远是配套出现的，打包后就再也不会传错顺序。");
    buf_free(&buf);

    return 0;
}
