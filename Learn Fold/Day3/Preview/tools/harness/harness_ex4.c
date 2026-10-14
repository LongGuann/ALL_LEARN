/* ============================================================
 * 练习 4 的测试台
 *
 * 手工跑：
 *   cd Preview
 *   gcc -O2 -Wall -Wextra -DTEST_NO_MAIN -I exercises -o /tmp/h4 tools/harness/harness_ex4.c
 *   /tmp/h4
 * ============================================================ */
#include <stddef.h>
#include <stdio.h>
#include <stdlib.h>

#include "ex4_struct.c"         /* 你的实现 */

static int g_pass = 0, g_fail = 0;

static void check(int cond, const char *what) {
    if (cond) {
        g_pass++;
    } else {
        g_fail++;
        printf("  [失败] %s\n", what);
    }
}

static void test_point_moved(void) {
    puts("任务 A · point_moved（值传递）");

    Point p = { 1, 2 };
    Point q = point_moved(p, 10, 20);
    check(q.x == 11 && q.y == 22, "point_moved({1,2}, 10, 20) 应该返回 {11,22}");
    check(p.x == 1 && p.y == 2, "原参数 p 不该被改动 —— 这一题考的就是这个");

    Point n = { -5, -5 };
    Point m = point_moved(n, -1, -2);
    check(m.x == -6 && m.y == -7, "负坐标也要对：{-5,-5} 移动 (-1,-2) 得到 {-6,-7}");
    check(n.x == -5 && n.y == -5, "原参数当然还是 {-5,-5}");

    Point z = { 3, 4 };
    Point same = point_moved(z, 0, 0);
    check(same.x == 3 && same.y == 4, "移动 (0,0) 应该原样返回");
    puts("");
}

static void test_point_move_ip(void) {
    puts("任务 B · point_move_ip（指针传递）");

    Point p = { 1, 2 };
    point_move_ip(&p, 10, 20);
    check(p.x == 11 && p.y == 22, "就地移动之后 p 应该变成 {11,22}");

    Point n = { -5, -5 };
    point_move_ip(&n, 1, 2);
    check(n.x == -4 && n.y == -3, "负坐标也要对");

    point_move_ip(&n, 0, 0);
    check(n.x == -4 && n.y == -3, "dx = dy = 0 时不该有任何变化");

    /* 和任务 A 对照：同样是"移动"，一个改了原来的，一个没改 */
    Point a = { 1, 2 };
    Point b = point_moved(a, 10, 20);
    check(a.x == 1 && a.y == 2 && b.x == 11 && b.y == 22,
          "对照检查：point_moved 不该改 a，返回值才是新点");
    puts("");
}

static void test_rect_area(void) {
    puts("任务 C · rect_area");

    Rect r1 = { { 0, 0 }, { 10, 20 } };
    check(rect_area(&r1) == 200, "10 x 20 的矩形面积是 200");

    Rect r2 = { { 2, 3 }, { 5, 7 } };
    check(rect_area(&r2) == 12, "宽 3 高 4 的矩形面积是 12");

    Rect r3 = { { 0, 0 }, { 0, 0 } };
    check(rect_area(&r3) == 0, "退化成点的矩形面积是 0");

    Rect r4 = { { 1, 1 }, { 2, 2 } };
    check(rect_area(&r4) == 1, "1 x 1 的单位矩形面积是 1");

    Rect r5 = { { -3, -2 }, { 2, 3 } };
    check(rect_area(&r5) == 25, "跨过原点的矩形：宽 5 高 5，面积 25");

    /* 这一条是故意留的：100000 * 100000 = 100 亿，int 装不下（上限约 21 亿）。
     * 所以返回类型才特意给成 long，乘法也得在 long 里做。*/
    Rect r6 = { { 0, 0 }, { 100000, 100000 } };
    check(rect_area(&r6) == 10000000000L,
          "大矩形 100000 x 100000 = 10000000000（int 装不下，乘法要在 long 里做）");
    puts("");
}

static void test_rect_center(void) {
    puts("任务 D · rect_center（结果通过指针带出来）");

    /* 先塞一个哨兵值：如果函数什么都没往外写，检查就会拿到这个 -12345，
     * 一眼能看出"结果根本没被写出来"。（同时也避免读未初始化的变量。）*/
    Point c = { -12345, -12345 };
    Rect r1 = { { 0, 0 }, { 10, 20 } };
    rect_center(&r1, &c);
    check(c.x == 5 && c.y == 10, "矩形 {{0,0},{10,20}} 的中心是 {5,10}");

    Rect r2 = { { 2, 3 }, { 5, 7 } };
    rect_center(&r2, &c);
    check(c.x == 3 && c.y == 5, "矩形 {{2,3},{5,7}} 的中心是 {3,5}");

    Rect r3 = { { -4, -6 }, { 0, 0 } };
    rect_center(&r3, &c);
    check(c.x == -2 && c.y == -3, "负坐标矩形 {{-4,-6},{0,0}} 的中心是 {-2,-3}");

    /* 先把 out 塞满垃圾值，确认学生真的往里写了 */
    Point dirty = { -999, -999 };
    Rect r4 = { { 0, 0 }, { 8, 8 } };
    rect_center(&r4, &dirty);
    check(dirty.x == 4 && dirty.y == 4, "结果要真的写进 out 指向的那个点里");
    puts("");
}

static void test_cmp_student(void) {
    puts("任务 E · cmp_student_by_score_desc");

    /* 先直接验符号约定 */
    Student hi = { "高", 90 };
    Student lo = { "低", 60 };
    check(cmp_student_by_score_desc(&hi, &lo) < 0,
          "90 分 vs 60 分：90 分那个在前 → 比较器应该返回负数");
    check(cmp_student_by_score_desc(&lo, &hi) > 0,
          "60 分 vs 90 分：60 分那个在后 → 比较器应该返回正数");
    Student e1 = { "甲", 80 };
    Student e2 = { "乙", 80 };
    check(cmp_student_by_score_desc(&e1, &e2) == 0, "分数相同时返回 0");

    /* 再交给 qsort 真的排一次 */
    Student cls[] = {
        { "甲", 70 }, { "乙", 95 }, { "丙", 88 }, { "丁", 95 },
    };
    size_t n = sizeof cls / sizeof cls[0];
    qsort(cls, n, sizeof cls[0], cmp_student_by_score_desc);

    int non_increasing = 1;
    for (size_t i = 1; i < n; i++) {
        if (cls[i - 1].score < cls[i].score) non_increasing = 0;
    }
    check(non_increasing, "排序之后分数必须从高到低（不递增）");
    check(cls[0].score == 95 && cls[1].score == 95, "前两名都该是 95 分");
    check(cls[3].score == 70, "最后一名该是 70 分（说明整体真的排了）");

    int sum = 0;
    for (size_t i = 0; i < n; i++) sum += cls[i].score;
    check(sum == 70 + 95 + 88 + 95, "排序不该弄丢或弄多任何人");
    puts("");
}

static void test_count_at_least(void) {
    puts("任务 F · count_score_at_least");

    Student cls[] = {
        { "甲", 95 }, { "乙", 95 }, { "丙", 88 }, { "丁", 70 },
    };
    size_t n = sizeof cls / sizeof cls[0];

    check(count_score_at_least(cls, n, 60) == 4, "阈值 60：4 个人全达标");
    check(count_score_at_least(cls, n, 88) == 3, "阈值 88：88/95/95 达标，70 不行 → 3 个");
    check(count_score_at_least(cls, n, 89) == 2, "阈值 89：只有两个 95 达标");
    check(count_score_at_least(cls, n, 95) == 2, "阈值 95：等于阈值也算达标 → 2 个");
    check(count_score_at_least(cls, n, 96) == 0, "阈值 96：没人达标");
    check(count_score_at_least(cls, 0, 0) == 0, "n = 0 时应该返回 0（而且不能崩）");
    check(count_score_at_least(cls, n, 0) == 4, "阈值 0：全都达标");
    puts("");
}

int main(void) {
    puts("========== 练习 4 · 结构体初步 ==========\n");
    test_point_moved();
    test_point_move_ip();
    test_rect_area();
    test_rect_center();
    test_cmp_student();
    test_count_at_least();

    printf("__RESULT__ pass=%d fail=%d\n", g_pass, g_fail);
    /* 显式冲刷 stdout：ASan 在退出时报告问题会直接 _exit，
     * 不冲刷的话缓冲区里的输出就丢了（管道/文件是块缓冲）。*/
    fflush(stdout);
    return g_fail == 0 ? 0 : 1;
}
