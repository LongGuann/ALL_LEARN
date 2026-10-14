/* ============================================================
 * 练习 4 的参考实现
 *
 * 想把这份跑起来：python3 tools/check.py ex4 --reference
 * ============================================================ */
#include <stddef.h>

/* 类型定义和题面里给的一致（参考实现要能顶替你的文件被测试台 include）*/
typedef struct { int x; int y; } Point;
typedef struct { Point lt; Point rb; } Rect;
typedef struct { char name[16]; int score; } Student;

/* ------------------------------------------------------------
 * 任务 A：传值 —— 参数 p 是外面那个点的一份拷贝，
 * 改它不影响外面；改好的那份靠 return 交出去。
 * 注意：p.x 直接用点号，因为 p 本身就是结构体（不是指针）。
 * ------------------------------------------------------------ */
Point point_moved(Point p, int dx, int dy) {
    p.x += dx;
    p.y += dy;
    return p;
}

/* ------------------------------------------------------------
 * 任务 B：传指针 —— 参数是指针，所以要用箭头。
 * ------------------------------------------------------------ */
void point_move_ip(Point *p, int dx, int dy) {
    p->x += dx;
    p->y += dy;
}

/* ------------------------------------------------------------
 * 任务 C：先减再乘。
 *
 * 注意那两处 (long) 强制转换：如果直接写
 *     (r->rb.x - r->lt.x) * (r->rb.y - r->lt.y)
 * 整个乘法是在 int 里算的，100000 * 100000 会溢出。
 * 只要有一个操作数是 long，另一个就会自动跟着提升 —— 所以转一个就够，
 * 两个都转也无妨（更清楚）。
 * ------------------------------------------------------------ */
long rect_area(const Rect *r) {
    long w = (long)r->rb.x - (long)r->lt.x;
    long h = (long)r->rb.y - (long)r->lt.y;
    return w * h;
}

/* ------------------------------------------------------------
 * 任务 D：结果通过 out 写出去。
 * 函数本身是 void —— 因为它不需要"返回"什么，它已经把答案放进 out 了。
 * ------------------------------------------------------------ */
void rect_center(const Rect *r, Point *out) {
    out->x = (r->lt.x + r->rb.x) / 2;
    out->y = (r->lt.y + r->rb.y) / 2;
}

/* ------------------------------------------------------------
 * 任务 E：分数高的排前面。
 *
 * 记号提醒：(y->score > x->score) 为真时值是 1。
 * 我们想表达"y 的分数比 x 高 → x 应该排后面 → 返回正数"，
 * 所以写成 (y > x) - (y < x) 正好对得上。
 * ------------------------------------------------------------ */
int cmp_student_by_score_desc(const void *a, const void *b) {
    const Student *x = a;
    const Student *y = b;
    return (y->score > x->score) - (y->score < x->score);
}

/* ------------------------------------------------------------
 * 任务 F：注意 arr[i] 是结构体本身，所以用点号取 score。
 * （如果参数是 Student **，那 arr[i] 就是指针，才要用箭头。）
 * ------------------------------------------------------------ */
size_t count_score_at_least(const Student *arr, size_t n, int threshold) {
    size_t count = 0;
    for (size_t i = 0; i < n; i++) {
        if (arr[i].score >= threshold) count++;
    }
    return count;
}
