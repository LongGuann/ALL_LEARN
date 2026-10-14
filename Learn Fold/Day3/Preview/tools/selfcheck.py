#!/usr/bin/env python3
# -*- coding: utf-8 -*-
"""给 check.py 做体检：装 20 个"故意写错"的实现，看它抓不抓得住。

用法（在 Preview/ 目录下）：
    python3 tools/selfcheck.py

它为什么存在：
    一套自测脚本最怕的不是"太严"，而是"太松" —— 你写错了它还说通过，
    那才是最坏的。所以 Day2 那套脚本我当时做了双向验证
    （正确实现全过 + 故意写错的被准确抓出），这一套用同样的办法体检。

    跑一遍这个脚本，你就不用"相信"check.py 好用 —— 你会**看到**它好用。

顺带的价值：
    这 20 个错误实现不是随便编的，全是初学者真会犯、而且很容易漏掉的错。
    挨个看一眼"错在哪、被哪条测试抓住"，比读十条干巴巴的注意事项有用。
"""
import os
import shutil
import subprocess
import sys
import tempfile

SRC = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))

# ---------------- ex1 的错误变体 ----------------
EX1_HDR = """#include <stddef.h>
"""
EX1 = {
 "A1 忘了给 dst 补 '\\0'": EX1_HDR + """
size_t filter_chars(char *dst, const char *src, int (*keep)(char)) {
    size_t n = 0;
    for (size_t i = 0; src[i]; i++) if (keep(src[i])) dst[n++] = src[i];
    return n;            /* 没写 dst[n] = '\\0' */
}
void map_ints(int *arr, size_t n, int (*fn)(int)) { for (size_t i=0;i<n;i++) arr[i]=fn(arr[i]); }
int cmp_by_abs(const void *a, const void *b) {
    int x=*(const int*)a, y=*(const int*)b; int ax=x<0?-x:x, ay=y<0?-y:y;
    return (ax>ay)-(ax<ay);
}
size_t count_if(const char *s, int (*pred)(char)) {
    size_t n=0; for (size_t i=0;s[i];i++) if (pred(s[i])) n++; return n;
}
""",
 "B1 map_ints 写成 i < n-1（漏掉最后一个）": EX1_HDR + """
size_t filter_chars(char *dst, const char *src, int (*keep)(char)) {
    size_t n = 0;
    for (size_t i = 0; src[i]; i++) if (keep(src[i])) dst[n++] = src[i];
    dst[n] = '\\0'; return n;
}
void map_ints(int *arr, size_t n, int (*fn)(int)) { for (size_t i=0;i+1<n;i++) arr[i]=fn(arr[i]); }
int cmp_by_abs(const void *a, const void *b) {
    int x=*(const int*)a, y=*(const int*)b; int ax=x<0?-x:x, ay=y<0?-y:y;
    return (ax>ay)-(ax<ay);
}
size_t count_if(const char *s, int (*pred)(char)) {
    size_t n=0; for (size_t i=0;s[i];i++) if (pred(s[i])) n++; return n;
}
""",
 "C1 比较器忘了取绝对值（直接比大小）": EX1_HDR + """
size_t filter_chars(char *dst, const char *src, int (*keep)(char)) {
    size_t n = 0;
    for (size_t i = 0; src[i]; i++) if (keep(src[i])) dst[n++] = src[i];
    dst[n] = '\\0'; return n;
}
void map_ints(int *arr, size_t n, int (*fn)(int)) { for (size_t i=0;i<n;i++) arr[i]=fn(arr[i]); }
int cmp_by_abs(const void *a, const void *b) {
    int x=*(const int*)a, y=*(const int*)b;
    return (x>y)-(x<y);              /* 按原值比，不是按绝对值 */
}
size_t count_if(const char *s, int (*pred)(char)) {
    size_t n=0; for (size_t i=0;s[i];i++) if (pred(s[i])) n++; return n;
}
""",
}

# ---------------- ex2 的错误变体 ----------------
EX2 = {
 "A1 计数器忘了 static（普通局部变量）": """
#include <stddef.h>
static int g_ticket = 0;
int next_ticket(void) { int counter = 0; counter++; return counter; }   /* 少了 static */
void reset_tickets(void) { g_ticket = 0; }
int running_max(int x) {
    static int seen = 0, best = 0;
    if (!seen || x > best) { best = x; seen = 1; }
    return best;
}
static int helper_only_local(void) { return 7; }
int call_helper(void) { return helper_only_local() * 10; }
static inline int tiny(int x) { return x + 1; }
""",
 "C1 running_max 的初值写成 0": """
#include <stddef.h>
static int g_ticket = 0;
int next_ticket(void) { g_ticket++; return g_ticket; }
void reset_tickets(void) { g_ticket = 0; }
int running_max(int x) { static int best = 0; if (x > best) best = x; return best; }
static int helper_only_local(void) { return 7; }
int call_helper(void) { return helper_only_local() * 10; }
static inline int tiny(int x) { return x + 1; }
""",
 "D1 helper 忘了加 static（还是全局可见）": """
#include <stddef.h>
static int g_ticket = 0;
int next_ticket(void) { g_ticket++; return g_ticket; }
void reset_tickets(void) { g_ticket = 0; }
int running_max(int x) {
    static int seen = 0, best = 0;
    if (!seen || x > best) { best = x; seen = 1; }
    return best;
}
int helper_only_local(void) { return 7; }      /* 少了 static */
int call_helper(void) { return helper_only_local() * 10; }
static inline int tiny(int x) { return x + 1; }
""",
 "D2 call_helper 也被写成 static（该可见的藏起来了）": """
#include <stddef.h>
static int g_ticket = 0;
int next_ticket(void) { g_ticket++; return g_ticket; }
void reset_tickets(void) { g_ticket = 0; }
int running_max(int x) {
    static int seen = 0, best = 0;
    if (!seen || x > best) { best = x; seen = 1; }
    return best;
}
static int helper_only_local(void) { return 7; }
static int call_helper(void) { return helper_only_local() * 10; }   /* 不该 static */
static inline int tiny(int x) { return x + 1; }
""",
}

# ---------------- ex3 的错误变体 ----------------
EX3 = {
 "A1 fact 漏了 n<0 的出口（无限递归）": """
#include <stddef.h>
long fact(int n) { if (n == 0) return 1; return (long)n * fact(n - 1); }
size_t my_strlen(const char *s) { if (!*s) return 0; return 1 + my_strlen(s + 1); }
static int pal_range(const char *l, const char *r) {
    if (l >= r) return 1; if (*l != *r) return 0; return pal_range(l+1, r-1);
}
int is_palindrome(const char *s) {
    size_t n = my_strlen(s); return n < 2 ? 1 : pal_range(s, s + n - 1);
}
long bsearch_rec(const int *arr, size_t n, int target) {
    if (n == 0) return -1;
    size_t mid = n/2;
    if (arr[mid] == target) return (long)mid;
    if (arr[mid] > target) return bsearch_rec(arr, mid, target);
    long r = bsearch_rec(arr+mid+1, n-mid-1, target);
    return r < 0 ? -1 : r + (long)mid + 1;
}
""",
 "B1 my_strlen 用循环写（该递归却没递归）": """
#include <stddef.h>
long fact(int n) { if (n < 0) return 0; if (n == 0) return 1; return (long)n * fact(n-1); }
size_t my_strlen(const char *s) { size_t n = 0; while (s[n]) n++; return n; }
static int pal_range(const char *l, const char *r) {
    if (l >= r) return 1; if (*l != *r) return 0; return pal_range(l+1, r-1);
}
int is_palindrome(const char *s) {
    size_t n = my_strlen(s); return n < 2 ? 1 : pal_range(s, s + n - 1);
}
long bsearch_rec(const int *arr, size_t n, int target) {
    if (n == 0) return -1;
    size_t mid = n/2;
    if (arr[mid] == target) return (long)mid;
    if (arr[mid] > target) return bsearch_rec(arr, mid, target);
    long r = bsearch_rec(arr+mid+1, n-mid-1, target);
    return r < 0 ? -1 : r + (long)mid + 1;
}
""",
 "C1 回文只比较首尾（abca 会误判）": """
#include <stddef.h>
long fact(int n) { if (n < 0) return 0; if (n == 0) return 1; return (long)n * fact(n-1); }
size_t my_strlen(const char *s) { if (!*s) return 0; return 1 + my_strlen(s + 1); }
int is_palindrome(const char *s) {
    size_t n = my_strlen(s);
    if (n < 2) return 1;
    return s[0] == s[n-1];      /* 只看首尾 */
}
long bsearch_rec(const int *arr, size_t n, int target) {
    if (n == 0) return -1;
    size_t mid = n/2;
    if (arr[mid] == target) return (long)mid;
    if (arr[mid] > target) return bsearch_rec(arr, mid, target);
    long r = bsearch_rec(arr+mid+1, n-mid-1, target);
    return r < 0 ? -1 : r + (long)mid + 1;
}
""",
 "D1 bsearch 忘了处理 n==0（空数组越界读）": """
#include <stddef.h>
long fact(int n) { if (n < 0) return 0; if (n == 0) return 1; return (long)n * fact(n-1); }
size_t my_strlen(const char *s) { if (!*s) return 0; return 1 + my_strlen(s + 1); }
static int pal_range(const char *l, const char *r) {
    if (l >= r) return 1; if (*l != *r) return 0; return pal_range(l+1, r-1);
}
int is_palindrome(const char *s) {
    size_t n = my_strlen(s); return n < 2 ? 1 : pal_range(s, s + n - 1);
}
long bsearch_rec(const int *arr, size_t n, int target) {
    size_t mid = n/2;
    if (arr[mid] == target) return (long)mid;     /* n==0 时越界读 arr[0] */
    if (arr[mid] > target) return bsearch_rec(arr, mid, target);
    long r = bsearch_rec(arr+mid+1, n-mid-1, target);
    return r < 0 ? -1 : r + (long)mid + 1;
}
""",
 "D2 bsearch 右半边下标忘了换算回全局": """
#include <stddef.h>
long fact(int n) { if (n < 0) return 0; if (n == 0) return 1; return (long)n * fact(n-1); }
size_t my_strlen(const char *s) { if (!*s) return 0; return 1 + my_strlen(s + 1); }
static int pal_range(const char *l, const char *r) {
    if (l >= r) return 1; if (*l != *r) return 0; return pal_range(l+1, r-1);
}
int is_palindrome(const char *s) {
    size_t n = my_strlen(s); return n < 2 ? 1 : pal_range(s, s + n - 1);
}
long bsearch_rec(const int *arr, size_t n, int target) {
    if (n == 0) return -1;
    size_t mid = n/2;
    if (arr[mid] == target) return (long)mid;
    if (arr[mid] > target) return bsearch_rec(arr, mid, target);
    return bsearch_rec(arr+mid+1, n-mid-1, target);   /* 直接返回，没加偏移 */
}
""",
}

# ---------------- ex4 的错误变体 ----------------
EX4_TYPES = """
#include <stddef.h>
typedef struct { int x; int y; } Point;
typedef struct { Point lt; Point rb; } Rect;
typedef struct { char name[16]; int score; } Student;
"""
EX4 = {
 "A1 point_moved 忘了真的移动": EX4_TYPES + """
Point point_moved(Point p, int dx, int dy) { (void)dx; (void)dy; return p; }
void point_move_ip(Point *p, int dx, int dy) { p->x += dx; p->y += dy; }
long rect_area(const Rect *r) {
    long w=(long)r->rb.x-(long)r->lt.x, h=(long)r->rb.y-(long)r->lt.y; return w*h;
}
void rect_center(const Rect *r, Point *o) {
    o->x=(r->lt.x+r->rb.x)/2; o->y=(r->lt.y+r->rb.y)/2;
}
int cmp_student_by_score_desc(const void *a, const void *b) {
    const Student *x=a, *y=b; return (y->score>x->score)-(y->score<x->score);
}
size_t count_score_at_least(const Student *a, size_t n, int t) {
    size_t c=0; for (size_t i=0;i<n;i++) if (a[i].score>=t) c++; return c;
}
""",
 "C1 rect_area 用 int 做乘法（大矩形溢出）": EX4_TYPES + """
Point point_moved(Point p, int dx, int dy) { p.x+=dx; p.y+=dy; return p; }
void point_move_ip(Point *p, int dx, int dy) { p->x += dx; p->y += dy; }
long rect_area(const Rect *r) {
    return (r->rb.x - r->lt.x) * (r->rb.y - r->lt.y);    /* int 乘法，会溢出 */
}
void rect_center(const Rect *r, Point *o) {
    o->x=(r->lt.x+r->rb.x)/2; o->y=(r->lt.y+r->rb.y)/2;
}
int cmp_student_by_score_desc(const void *a, const void *b) {
    const Student *x=a, *y=b; return (y->score>x->score)-(y->score<x->score);
}
size_t count_score_at_least(const Student *a, size_t n, int t) {
    size_t c=0; for (size_t i=0;i<n;i++) if (a[i].score>=t) c++; return c;
}
""",
 "E1 比较器写成从低到高（方向反了）": EX4_TYPES + """
Point point_moved(Point p, int dx, int dy) { p.x+=dx; p.y+=dy; return p; }
void point_move_ip(Point *p, int dx, int dy) { p->x += dx; p->y += dy; }
long rect_area(const Rect *r) {
    long w=(long)r->rb.x-(long)r->lt.x, h=(long)r->rb.y-(long)r->lt.y; return w*h;
}
void rect_center(const Rect *r, Point *o) {
    o->x=(r->lt.x+r->rb.x)/2; o->y=(r->lt.y+r->rb.y)/2;
}
int cmp_student_by_score_desc(const void *a, const void *b) {
    const Student *x=a, *y=b; return (x->score>y->score)-(x->score<y->score);  /* 反了 */
}
size_t count_score_at_least(const Student *a, size_t n, int t) {
    size_t c=0; for (size_t i=0;i<n;i++) if (a[i].score>=t) c++; return c;
}
""",
 "D1 rect_center 少写一个成员（y 没赋值）": EX4_TYPES + """
Point point_moved(Point p, int dx, int dy) { p.x+=dx; p.y+=dy; return p; }
void point_move_ip(Point *p, int dx, int dy) { p->x += dx; p->y += dy; }
long rect_area(const Rect *r) {
    long w=(long)r->rb.x-(long)r->lt.x, h=(long)r->rb.y-(long)r->lt.y; return w*h;
}
void rect_center(const Rect *r, Point *o) { o->x=(r->lt.x+r->rb.x)/2; }   /* 忘了 o->y */
int cmp_student_by_score_desc(const void *a, const void *b) {
    const Student *x=a, *y=b; return (y->score>x->score)-(y->score<x->score);
}
size_t count_score_at_least(const Student *a, size_t n, int t) {
    size_t c=0; for (size_t i=0;i<n;i++) if (a[i].score>=t) c++; return c;
}
""",
}

# ---------------- ex5 的错误变体 ----------------
EX5_HDR = """
#include <stddef.h>
#include <stdlib.h>
typedef struct { int *data; size_t len; size_t cap; } IntVec;
#define VEC_MIN_CAP 4
"""
EX5_GOOD_TAIL = """
static long sum_from(const int *a, size_t n) {
    if (n == 0) return 0; return (long)a[0] + sum_from(a + 1, n - 1);
}
long vec_sum_rec(const IntVec *v) { return sum_from(v->data, v->len); }
size_t vec_count_if(const IntVec *v, int (*pred)(int)) {
    size_t c=0; for (size_t i=0;i<v->len;i++) if (pred(v->data[i])) c++; return c;
}
void vec_sort(IntVec *v, int (*cmp)(const void*,const void*)) {
    qsort(v->data, v->len, sizeof *v->data, cmp);
}
"""
EX5 = {
 "B1 push 忘了更新 cap（数据被覆盖）": EX5_HDR + """
int vec_init(IntVec *v, size_t cap) {
    if (cap < VEC_MIN_CAP) cap = VEC_MIN_CAP;
    v->data = malloc(cap * sizeof *v->data);
    if (!v->data) return 0;
    v->len = 0; v->cap = cap; return 1;
}
int vec_push(IntVec *v, int x) {
    if (v->len == v->cap) {
        int *nd = realloc(v->data, v->cap * 2 * sizeof *nd);
        if (!nd) return 0;
        v->data = nd;                 /* 忘了更新 v->cap —— 下次还会在同一个位置扩容 */
    }
    v->data[v->len++] = x; return 1;
}
void vec_free(IntVec *v) { free(v->data); v->data=NULL; v->len=0; v->cap=0; }
""" + EX5_GOOD_TAIL,
 "C1 vec_free 忘了把指针置空": EX5_HDR + """
int vec_init(IntVec *v, size_t cap) {
    if (cap < VEC_MIN_CAP) cap = VEC_MIN_CAP;
    v->data = malloc(cap * sizeof *v->data);
    if (!v->data) return 0;
    v->len = 0; v->cap = cap; return 1;
}
int vec_push(IntVec *v, int x) {
    if (v->len == v->cap) {
        size_t nc = v->cap * 2;
        int *nd = realloc(v->data, nc * sizeof *nd);
        if (!nd) return 0;
        v->data = nd; v->cap = nc;
    }
    v->data[v->len++] = x; return 1;
}
void vec_free(IntVec *v) { free(v->data); }     /* 没置空、没归零 */
""" + EX5_GOOD_TAIL,
 "B2 push 里直接 v->data = realloc(...)（经典泄漏坑）": EX5_HDR + """
int vec_init(IntVec *v, size_t cap) {
    if (cap < VEC_MIN_CAP) cap = VEC_MIN_CAP;
    v->data = malloc(cap * sizeof *v->data);
    if (!v->data) return 0;
    v->len = 0; v->cap = cap; return 1;
}
int vec_push(IntVec *v, int x) {
    if (v->len == v->cap) {
        size_t nc = v->cap * 2;
        v->data = realloc(v->data, nc * sizeof *v->data);   /* 返回值没接住 */
        v->cap = nc;
    }
    v->data[v->len++] = x; return 1;
}
void vec_free(IntVec *v) { free(v->data); v->data=NULL; v->len=0; v->cap=0; }
""" + EX5_GOOD_TAIL,
 "D1 求和用循环写（该递归却没递归）": EX5_HDR + """
int vec_init(IntVec *v, size_t cap) {
    if (cap < VEC_MIN_CAP) cap = VEC_MIN_CAP;
    v->data = malloc(cap * sizeof *v->data);
    if (!v->data) return 0;
    v->len = 0; v->cap = cap; return 1;
}
int vec_push(IntVec *v, int x) {
    if (v->len == v->cap) {
        size_t nc = v->cap * 2;
        int *nd = realloc(v->data, nc * sizeof *nd);
        if (!nd) return 0;
        v->data = nd; v->cap = nc;
    }
    v->data[v->len++] = x; return 1;
}
void vec_free(IntVec *v) { free(v->data); v->data=NULL; v->len=0; v->cap=0; }
long vec_sum_rec(const IntVec *v) {
    long s = 0; for (size_t i = 0; i < v->len; i++) s += v->data[i]; return s;
}
size_t vec_count_if(const IntVec *v, int (*pred)(int)) {
    size_t c=0; for (size_t i=0;i<v->len;i++) if (pred(v->data[i])) c++; return c;
}
void vec_sort(IntVec *v, int (*cmp)(const void*,const void*)) {
    qsort(v->data, v->len, sizeof *v->data, cmp);
}
""",
}

CASES = {
    "ex1": ("ex1_callback.c", EX1),
    "ex2": ("ex2_static.c", EX2),
    "ex3": ("ex3_recursion.c", EX3),
    "ex4": ("ex4_struct.c", EX4),
    "ex5": ("ex5_integration.c", EX5),
}


def main():
    tmp = tempfile.mkdtemp(prefix="day3-verify-")
    work = os.path.join(tmp, "Preview")
    shutil.copytree(SRC, work)
    exdir = os.path.join(work, "exercises")
    checker = os.path.join(work, "tools", "check.py")

    # 这两条是"写法要求"而不是"行为错误"：行为完全正确，只是没用递归写。
    # check.py 对递归只做软性提示、不判失败（理由见 README 第五节），
    # 所以它们"没被抓住"是设计如此，不是漏检。
    EXPECTED_SOFT = {
        "ex3 B1 my_strlen 用循环写（该递归却没递归）",
        "ex5 D1 求和用循环写（该递归却没递归）",
    }

    total = caught = soft = 0
    missed = []
    for key, (fname, variants) in CASES.items():
        for name, code in variants.items():
            total += 1
            with open(os.path.join(exdir, fname), "w", encoding="utf-8") as f:
                f.write(code)
            p = subprocess.run([sys.executable, checker, key, "--quiet"],
                               capture_output=True, text=True)
            got_caught = p.returncode != 0        # 退出码非 0 = 被抓住
            label = "%s %s" % (key, name)
            if got_caught:
                caught += 1
                mark = "抓住了"
            elif label in EXPECTED_SOFT:
                soft += 1
                mark = "提示了"     # 软性项，只出提示不判失败
            else:
                missed.append(label)
                mark = "漏掉!!"
            print("  [%s] %-4s %s" % (mark, key, name))

    print()
    print("故意写错的实现共 %d 个：" % total)
    print("  · 被判定为失败：%d 个" % caught)
    print("  · 只出提示不判失败（软性写法检查，预期内）：%d 个" % soft)
    if missed:
        print("  · 真漏掉了：%d 个 —— 这是脚本的 bug，得修" % len(missed))
        for m in missed:
            print("      -", m)
    else:
        print("  · 真漏掉：0 个")
    print()
    if not missed:
        print("结论：每一类【行为错误】都被准确抓出来了，check.py 可以放心用。")

    shutil.rmtree(tmp, ignore_errors=True)
    return 0 if not missed else 1


if __name__ == "__main__":
    sys.exit(main())
