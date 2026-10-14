/* ============================================================
 * 练习 1 的参考实现
 *
 * 卡住超过 40 分钟再看，先自己想。
 * 想把这份跑起来：python3 tools/check.py ex1 --reference
 * ============================================================ */
#include <stddef.h>

size_t filter_chars(char *dst, const char *src, int (*keep)(char)) {
    size_t n = 0;
    for (size_t i = 0; src[i] != '\0'; i++) {
        if (keep(src[i])) {         /* 条件是从外面传进来的 */
            dst[n++] = src[i];
        }
    }
    dst[n] = '\0';                  /* 别忘了结尾！挑 0 个也要补 */
    return n;
}

void map_ints(int *arr, size_t n, int (*fn)(int)) {
    for (size_t i = 0; i < n; i++) {
        arr[i] = fn(arr[i]);        /* 用结果覆盖原来的元素 */
    }
}

int cmp_by_abs(const void *a, const void *b) {
    int x = *(const int *)a;        /* 先转回真实类型才能用 */
    int y = *(const int *)b;
    int ax = x < 0 ? -x : x;
    int ay = y < 0 ? -y : y;
    return (ax > ay) - (ax < ay);   /* 老配方：不用减法，避免溢出 */
}

size_t count_if(const char *s, int (*pred)(char)) {
    size_t n = 0;
    for (size_t i = 0; s[i] != '\0'; i++) {
        if (pred(s[i])) n++;
    }
    return n;
}
