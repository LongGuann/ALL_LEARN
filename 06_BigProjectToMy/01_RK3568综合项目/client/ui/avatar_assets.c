/**
 * @file    avatar_assets.c
 * @brief   内置程序化卡通头像绘制与多格式本地图片流式解码导入实现
 * @details 内置 2D 软件光栅化绘制 8 款 64x64 BGRA8888（LVGL ARGB8888）头像；
 *          本地图片导入复用 LVGL 内置 lodepng 与 TJpgDec，并自研 24/32-bit BMP 解析，
 *          零第三方系统库依赖，适配 PC 仿真与 RK3568 嵌入式端。
 */
#include "avatar_assets.h"

#include <ctype.h>
#include <dirent.h>
#include <fcntl.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

#include "log.h"
#include "src/libs/lodepng/lodepng.h"
#include "src/libs/tjpgd/tjpgd.h"

/* 头像静态像素缓冲区、描述符及运行态元数据 */
static uint8_t        g_bufs[AVATAR_IMG_COUNT][AVATAR_IMG_SIZE * AVATAR_IMG_SIZE * 4]; /* g_bufs: 8 个槽位的 64x64 BGRA8888 原始像素缓冲区 */
static lv_image_dsc_t g_dscs[AVATAR_IMG_COUNT];                                        /* g_dscs: 绑定至 g_bufs 的 LVGL 静态图像描述符表 */
static bool           g_is_custom[AVATAR_IMG_COUNT];                                   /* g_is_custom: 各槽位是否已加载自定义本地图片标志 */
static bool           g_inited = false;                                                /* g_inited: 资源模块初始化完成标志 */

/* 8 款内置卡通头像默认中文名称表 */
static const char *g_avatar_names[AVATAR_IMG_COUNT] = {
    "极客机甲", "软萌橘猫", "星际宇航", "暖心柴犬",
    "国宝熊猫", "活力小狐", "森林小熊", "星云萌兔"
};

/**
 * @brief  向 64x64 位图指定坐标写入带 Alpha 混合的像素（LVGL 9 ARGB8888 内存字节序为 B, G, R, A）
 * @param  buf  目标位图缓冲区首地址
 * @param  x    像素横坐标（0 ~ AVATAR_IMG_SIZE-1）
 * @param  y    像素纵坐标（0 ~ AVATAR_IMG_SIZE-1）
 * @param  rgb  24 位 RGB 颜色值（0xRRGGBB）
 * @param  a    不透明度（0 全透明 ~ 255 不透明）
 */
static void put_px_alpha(uint8_t *buf, int x, int y, uint32_t rgb, uint8_t a)
{
    if (x < 0 || x >= AVATAR_IMG_SIZE || y < 0 || y >= AVATAR_IMG_SIZE || a == 0) return;
    uint8_t *p = &buf[(y * AVATAR_IMG_SIZE + x) * 4]; /* p: 目标像素首字节指针（B/G/R/A） */
    uint8_t nr = (uint8_t)((rgb >> 16) & 0xFF);
    uint8_t ng = (uint8_t)((rgb >> 8) & 0xFF);
    uint8_t nb = (uint8_t)(rgb & 0xFF);

    if (a == 255 || p[3] == 0) {
        p[0] = nb; p[1] = ng; p[2] = nr; p[3] = a;
    } else {
        int ia = 255 - a; /* ia: 背景权重（255 - 前景 alpha） */
        p[0] = (uint8_t)((nb * a + p[0] * ia) / 255);
        p[1] = (uint8_t)((ng * a + p[1] * ia) / 255);
        p[2] = (uint8_t)((nr * a + p[2] * ia) / 255);
        p[3] = 255;
    }
}

/**
 * @brief  用垂直线性渐变色填充整个 64x64 位图背景
 * @param  buf      目标位图缓冲区
 * @param  top_rgb  顶部起始 RGB 颜色
 * @param  bot_rgb  底部结束 RGB 颜色
 */
static void fill_grad_bg(uint8_t *buf, uint32_t top_rgb, uint32_t bot_rgb)
{
    int r1 = (top_rgb >> 16) & 0xFF, g1 = (top_rgb >> 8) & 0xFF, b1 = top_rgb & 0xFF;
    int r2 = (bot_rgb >> 16) & 0xFF, g2 = (bot_rgb >> 8) & 0xFF, b2 = bot_rgb & 0xFF;
    for (int y = 0; y < AVATAR_IMG_SIZE; y++) {
        int r = r1 + (r2 - r1) * y / (AVATAR_IMG_SIZE - 1);
        int g = g1 + (g2 - g1) * y / (AVATAR_IMG_SIZE - 1);
        int b = b1 + (b2 - b1) * y / (AVATAR_IMG_SIZE - 1);
        uint32_t col = ((uint32_t)r << 16) | ((uint32_t)g << 8) | (uint32_t)b;
        for (int x = 0; x < AVATAR_IMG_SIZE; x++) {
            put_px_alpha(buf, x, y, col, 255);
        }
    }
}

/**
 * @brief  在位图上光栅化绘制带边缘 1px 抗锯齿的实心圆
 * @param  buf    目标位图缓冲区
 * @param  cx     圆心横坐标
 * @param  cy     圆心纵坐标
 * @param  rad    圆半径（单位：像素）
 * @param  rgb    填充 RGB 颜色
 * @param  alpha  不透明度（0~255）
 */
static void draw_circle(uint8_t *buf, float cx, float cy, float rad, uint32_t rgb, uint8_t alpha)
{
    int x0 = (int)(cx - rad - 2), x1 = (int)(cx + rad + 2);
    int y0 = (int)(cy - rad - 2), y1 = (int)(cy + rad + 2);
    for (int y = y0; y <= y1; y++) {
        for (int x = x0; x <= x1; x++) {
            float d = sqrtf((x - cx) * (x - cx) + (y - cy) * (y - cy));
            if (d <= rad - 0.5f) {
                put_px_alpha(buf, x, y, rgb, alpha);
            } else if (d < rad + 0.5f) {
                float cov = (rad + 0.5f - d); /* cov: 边缘像素亚像素覆盖率（0.0~1.0） */
                put_px_alpha(buf, x, y, rgb, (uint8_t)(alpha * cov));
            }
        }
    }
}

/**
 * @brief  在位图上绘制实心圆角矩形
 * @param  buf    目标位图缓冲区
 * @param  x0     左上角横坐标
 * @param  y0     左上角纵坐标
 * @param  w      矩形宽度（像素）
 * @param  h      矩形高度（像素）
 * @param  rad    四角圆角半径（像素）
 * @param  rgb    填充 RGB 颜色
 * @param  alpha  不透明度（0~255）
 */
static void draw_round_rect(uint8_t *buf, int x0, int y0, int w, int h, int rad, uint32_t rgb, uint8_t alpha)
{
    for (int y = y0; y < y0 + h; y++) {
        for (int x = x0; x < x0 + w; x++) {
            int dx = 0, dy = 0; /* dx/dy: 当前点相对最近圆角圆心的偏移量 */
            if (x < x0 + rad) dx = (x0 + rad) - x;
            else if (x >= x0 + w - rad) dx = x - (x0 + w - rad - 1);
            if (y < y0 + rad) dy = (y0 + rad) - y;
            else if (y >= y0 + h - rad) dy = y - (y0 + h - rad - 1);
            if (dx * dx + dy * dy <= rad * rad) {
                put_px_alpha(buf, x, y, rgb, alpha);
            }
        }
    }
}

/**
 * @brief  使用边缘叉积同侧判定法光栅化绘制实心三角形
 * @param  buf      目标位图缓冲区
 * @param  x1, y1   顶点 1 坐标
 * @param  x2, y2   顶点 2 坐标
 * @param  x3, y3   顶点 3 坐标
 * @param  rgb      填充 RGB 颜色
 */
static void draw_triangle(uint8_t *buf, float x1, float y1, float x2, float y2, float x3, float y3, uint32_t rgb)
{
    int minx = (int)fminf(x1, fminf(x2, x3)), maxx = (int)fmaxf(x1, fmaxf(x2, x3));
    int miny = (int)fminf(y1, fminf(y2, y3)), maxy = (int)fmaxf(y1, fmaxf(y2, y3));
    for (int y = miny; y <= maxy; y++) {
        for (int x = minx; x <= maxx; x++) {
            float d1 = (x - x2) * (y1 - y2) - (x1 - x2) * (y - y2);
            float d2 = (x - x3) * (y2 - y3) - (x2 - x3) * (y - y3);
            float d3 = (x - x1) * (y3 - y1) - (x3 - x1) * (y - y1);
            bool has_neg = (d1 < 0) || (d2 < 0) || (d3 < 0);
            bool has_pos = (d1 > 0) || (d2 > 0) || (d3 > 0);
            if (!(has_neg && has_pos)) put_px_alpha(buf, x, y, rgb, 255);
        }
    }
}

/**
 * @brief  沿扁椭圆弧线绘制卡通微笑嘴型
 * @param  buf  目标位图缓冲区
 * @param  cx   弧心横坐标
 * @param  cy   弧心纵坐标
 * @param  r    横向半径（像素）
 * @param  rgb  线条 RGB 颜色
 */
static void draw_smile(uint8_t *buf, float cx, float cy, float r, uint32_t rgb)
{
    for (float a = 0.25f; a <= 2.89f; a += 0.04f) {
        float x = cx + cosf(a) * r;
        float y = cy + sinf(a) * r * 0.65f;
        draw_circle(buf, x, y, 1.3f, rgb, 255);
    }
}

/**
 * @brief  按槽位编号程序化绘制对应的内置 64x64 卡通头像
 * @param  id   头像槽位编号（0~7）
 * @param  buf  目标 BGRA8888 像素缓冲区
 */
static void render_builtin_avatar(int id, uint8_t *buf)
{
    memset(buf, 0, AVATAR_IMG_SIZE * AVATAR_IMG_SIZE * 4);
    switch (id) {
        case 0: /* 极客机甲机器人 */
            fill_grad_bg(buf, 0x1D4ED8, 0x0EA5E9);
            draw_round_rect(buf, 29, 8, 6, 8, 2, 0xE2E8F0, 255);
            draw_circle(buf, 32, 8, 4.0f, 0xFACC15, 255);
            draw_round_rect(buf, 14, 16, 36, 32, 9, 0xF8FAFC, 255);
            draw_round_rect(buf, 19, 23, 26, 14, 5, 0x0F172A, 255);
            draw_circle(buf, 26, 30, 3.6f, 0x38BDF8, 255);
            draw_circle(buf, 38, 30, 3.6f, 0x38BDF8, 255);
            draw_round_rect(buf, 25, 41, 14, 3, 1, 0x64748B, 255);
            draw_round_rect(buf, 20, 49, 24, 15, 6, 0xCBD5E1, 255);
            break;

        case 1: /* 软萌橘猫 */
            fill_grad_bg(buf, 0xFEF3C7, 0xFDE68A);
            draw_triangle(buf, 13, 30, 17, 10, 30, 22, 0xF59E0B);
            draw_triangle(buf, 51, 30, 47, 10, 34, 22, 0xF59E0B);
            draw_triangle(buf, 17, 26, 19, 15, 26, 22, 0xFDA4AF);
            draw_triangle(buf, 47, 26, 45, 15, 38, 22, 0xFDA4AF);
            draw_circle(buf, 32, 36, 19.5f, 0xFB923C, 255);
            draw_circle(buf, 32, 41, 12.0f, 0xFFFBEB, 220);
            draw_circle(buf, 24, 34, 3.2f, 0x1E293B, 255);
            draw_circle(buf, 40, 34, 3.2f, 0x1E293B, 255);
            draw_circle(buf, 23, 33, 1.1f, 0xFFFFFF, 255);
            draw_circle(buf, 39, 33, 1.1f, 0xFFFFFF, 255);
            draw_circle(buf, 19, 40, 3.5f, 0xFB7185, 130);
            draw_circle(buf, 45, 40, 3.5f, 0xFB7185, 130);
            draw_circle(buf, 32, 39, 2.2f, 0xF43F5E, 255);
            draw_smile(buf, 32, 41, 4.5f, 0x7C2D12);
            break;

        case 2: /* 星际宇航员 */
            fill_grad_bg(buf, 0x0F172A, 0x312E81);
            draw_circle(buf, 10, 12, 1.3f, 0xFDE047, 255);
            draw_circle(buf, 52, 15, 1.6f, 0xFFFFFF, 220);
            draw_circle(buf, 54, 44, 1.2f, 0x93C5FD, 200);
            draw_round_rect(buf, 16, 46, 32, 18, 10, 0xE2E8F0, 255);
            draw_circle(buf, 32, 31, 18.0f, 0xF8FAFC, 255);
            draw_circle(buf, 32, 32, 13.0f, 0x1E293B, 255);
            draw_circle(buf, 26, 27, 4.5f, 0x38BDF8, 160);
            draw_circle(buf, 24, 25, 2.0f, 0xFFFFFF, 230);
            draw_round_rect(buf, 26, 52, 12, 6, 2, 0xEF4444, 255);
            break;

        case 3: /* 暖心柴犬 */
            fill_grad_bg(buf, 0xDBEAFE, 0x93C5FD);
            draw_triangle(buf, 14, 28, 18, 11, 29, 22, 0xD97706);
            draw_triangle(buf, 50, 28, 46, 11, 35, 22, 0xD97706);
            draw_circle(buf, 32, 37, 19.0f, 0xF59E0B, 255);
            draw_circle(buf, 32, 43, 14.0f, 0xFFFFFF, 240);
            draw_circle(buf, 25, 33, 2.8f, 0x1F2937, 255);
            draw_circle(buf, 39, 33, 2.8f, 0x1F2937, 255);
            draw_circle(buf, 25, 27, 2.2f, 0xFEF3C7, 255);
            draw_circle(buf, 39, 27, 2.2f, 0xFEF3C7, 255);
            draw_circle(buf, 32, 39, 3.0f, 0x111827, 255);
            draw_smile(buf, 32, 42, 5.0f, 0x111827);
            break;

        case 4: /* 国宝熊猫 */
            fill_grad_bg(buf, 0xDCFCE7, 0x86EFAC);
            draw_circle(buf, 17, 19, 7.5f, 0x111827, 255);
            draw_circle(buf, 47, 19, 7.5f, 0x111827, 255);
            draw_circle(buf, 32, 36, 19.0f, 0xFFFFFF, 255);
            draw_circle(buf, 24, 34, 5.8f, 0x111827, 255);
            draw_circle(buf, 40, 34, 5.8f, 0x111827, 255);
            draw_circle(buf, 25, 33, 2.0f, 0xFFFFFF, 255);
            draw_circle(buf, 39, 33, 2.0f, 0xFFFFFF, 255);
            draw_circle(buf, 32, 40, 2.6f, 0x111827, 255);
            draw_circle(buf, 18, 42, 3.2f, 0xFDA4AF, 150);
            draw_circle(buf, 46, 42, 3.2f, 0xFDA4AF, 150);
            draw_smile(buf, 32, 43, 4.2f, 0x111827);
            break;

        case 5: /* 活力小狐 */
            fill_grad_bg(buf, 0xFCE7F3, 0xF9A8D4);
            draw_triangle(buf, 12, 32, 16, 9, 30, 24, 0xEA580C);
            draw_triangle(buf, 52, 32, 48, 9, 34, 24, 0xEA580C);
            draw_circle(buf, 32, 37, 18.5f, 0xF97316, 255);
            draw_triangle(buf, 15, 42, 32, 54, 49, 42, 0xFFFFFF);
            draw_circle(buf, 24, 35, 3.0f, 0x1E293B, 255);
            draw_circle(buf, 40, 35, 3.0f, 0x1E293B, 255);
            draw_circle(buf, 23, 34, 1.0f, 0xFFFFFF, 255);
            draw_circle(buf, 39, 34, 1.0f, 0xFFFFFF, 255);
            draw_circle(buf, 32, 43, 2.6f, 0x1E293B, 255);
            break;

        case 6: /* 森林小熊 */
            fill_grad_bg(buf, 0xE0E7FF, 0xA5B4FC);
            draw_circle(buf, 17, 20, 7.5f, 0x92400E, 255);
            draw_circle(buf, 47, 20, 7.5f, 0x92400E, 255);
            draw_circle(buf, 17, 20, 4.0f, 0xFDE68A, 255);
            draw_circle(buf, 47, 20, 4.0f, 0xFDE68A, 255);
            draw_circle(buf, 32, 36, 19.0f, 0xB45309, 255);
            draw_circle(buf, 32, 42, 9.0f, 0xFEF3C7, 255);
            draw_circle(buf, 24, 33, 2.9f, 0x111827, 255);
            draw_circle(buf, 40, 33, 2.9f, 0x111827, 255);
            draw_circle(buf, 32, 39, 2.8f, 0x451A03, 255);
            draw_smile(buf, 32, 42, 4.0f, 0x451A03);
            break;

        default: /* 7: 星云萌兔 */
            fill_grad_bg(buf, 0xEDE9FE, 0xC4B5FD);
            draw_round_rect(buf, 18, 6, 10, 24, 5, 0xFFFFFF, 255);
            draw_round_rect(buf, 36, 6, 10, 24, 5, 0xFFFFFF, 255);
            draw_round_rect(buf, 21, 10, 4, 16, 2, 0xF472B6, 255);
            draw_round_rect(buf, 39, 10, 4, 16, 2, 0xF472B6, 255);
            draw_circle(buf, 32, 40, 17.5f, 0xFFFFFF, 255);
            draw_circle(buf, 25, 38, 2.9f, 0x1E1B4B, 255);
            draw_circle(buf, 39, 38, 2.9f, 0x1E1B4B, 255);
            draw_circle(buf, 20, 43, 3.2f, 0xF472B6, 150);
            draw_circle(buf, 44, 43, 3.2f, 0xF472B6, 150);
            draw_circle(buf, 32, 42, 2.0f, 0xEC4899, 255);
            draw_smile(buf, 32, 44, 3.8f, 0x4C1D95);
            break;
    }
}

/* ================= 本地图片解码与居中方形裁剪缩放 ================= */

/**
 * @brief  校验文件名后缀是否属于支持导入的图片格式
 * @param  name  文件名字符串
 * @return true 支持导入（.jpg/.jpeg/.png/.bmp/.raw）；false 不支持
 */
static bool has_img_ext(const char *name)
{
    const char *dot = strrchr(name, '.');
    if (!dot) return false;
    static const char *exts[] = { ".jpg", ".jpeg", ".png", ".bmp", ".raw", NULL };
    for (int i = 0; exts[i]; i++) {
        if (strcasecmp(dot, exts[i]) == 0) return true;
    }
    return false;
}

/**
 * @brief  将整个本地图片文件读入堆内存（限制最大 16MB 防止 OOM）
 * @param  path     文件路径
 * @param  out_len  成功时输出文件总字节数
 * @return 堆分配的文件内容缓冲区指针（调用方负责 free），失败返回 NULL
 */
static uint8_t *read_file_all(const char *path, size_t *out_len)
{
    struct stat st;
    if (stat(path, &st) != 0 || st.st_size <= 0 || st.st_size > 16 * 1024 * 1024) {
        return NULL;
    }
    int fd = open(path, O_RDONLY);
    if (fd < 0) return NULL;
    uint8_t *buf = (uint8_t *)malloc((size_t)st.st_size); /* buf: 完整文件内容缓冲区 */
    if (!buf) { close(fd); return NULL; }
    size_t got = 0; /* got: 累计已读取字节数 */
    while (got < (size_t)st.st_size) {
        ssize_t n = read(fd, buf + got, (size_t)st.st_size - got);
        if (n <= 0) break;
        got += (size_t)n;
    }
    close(fd);
    if (got != (size_t)st.st_size) { free(buf); return NULL; }
    *out_len = got;
    return buf;
}

/**
 * @brief  将 RGBA8888 源图按短边居中方形裁剪并双线性插值缩放为 64x64 BGRA8888
 * @param  rgba  源图 RGBA8888 像素数据指针
 * @param  w     源图宽度（像素）
 * @param  h     源图高度（像素）
 * @param  dst   输出 64x64 BGRA8888 缓冲区
 */
static void resample_rgba_to_bgra64(const uint8_t *rgba, int w, int h, uint8_t *dst)
{
    int side = (w < h) ? w : h; /* side: 居中裁剪正方形边长 */
    int ox = (w - side) / 2;    /* ox: 裁剪区域左上角横向偏移 */
    int oy = (h - side) / 2;    /* oy: 裁剪区域左上角纵向偏移 */

    for (int dy = 0; dy < AVATAR_IMG_SIZE; dy++) {
        float sy = oy + ((dy + 0.5f) * side / (float)AVATAR_IMG_SIZE) - 0.5f;
        int y0 = (int)floorf(sy);
        int y1 = y0 + 1;
        float fy = sy - y0;
        if (y0 < 0) { y0 = 0; fy = 0; }
        if (y1 >= h) y1 = h - 1;

        for (int dx = 0; dx < AVATAR_IMG_SIZE; dx++) {
            float sx = ox + ((dx + 0.5f) * side / (float)AVATAR_IMG_SIZE) - 0.5f;
            int x0 = (int)floorf(sx);
            int x1 = x0 + 1;
            float fx = sx - x0;
            if (x0 < 0) { x0 = 0; fx = 0; }
            if (x1 >= w) x1 = w - 1;

            const uint8_t *p00 = &rgba[(y0 * w + x0) * 4];
            const uint8_t *p10 = &rgba[(y0 * w + x1) * 4];
            const uint8_t *p01 = &rgba[(y1 * w + x0) * 4];
            const uint8_t *p11 = &rgba[(y1 * w + x1) * 4];

            float w00 = (1.0f - fx) * (1.0f - fy);
            float w10 = fx * (1.0f - fy);
            float w01 = (1.0f - fx) * fy;
            float w11 = fx * fy;

            uint8_t r = (uint8_t)(p00[0] * w00 + p10[0] * w10 + p01[0] * w01 + p11[0] * w11);
            uint8_t g = (uint8_t)(p00[1] * w00 + p10[1] * w10 + p01[1] * w01 + p11[1] * w11);
            uint8_t b = (uint8_t)(p00[2] * w00 + p10[2] * w10 + p01[2] * w01 + p11[2] * w11);
            uint8_t a = (uint8_t)(p00[3] * w00 + p10[3] * w10 + p01[3] * w01 + p11[3] * w11);

            uint8_t *out = &dst[(dy * AVATAR_IMG_SIZE + dx) * 4];
            out[0] = b; out[1] = g; out[2] = r; out[3] = a;
        }
    }
}

/**
 * @brief TJpgDec 流式分块解码与区域均值下采样上下文（约 64KB 恒定内存，适配高分辨率 JPEG）
 */
typedef struct {
    const uint8_t *data;                                    /* data: JPEG 原始字节流首地址 */
    size_t         len;                                     /* len: JPEG 字节流总长度 */
    size_t         pos;                                     /* pos: 当前顺序读取游标 */
    int            ox, oy, side;                            /* ox/oy/side: 居中方形裁剪区域起点与边长 */
    uint32_t       acc_r[AVATAR_IMG_SIZE * AVATAR_IMG_SIZE];/* acc_r: 各目标像素 R 通道累加器 */
    uint32_t       acc_g[AVATAR_IMG_SIZE * AVATAR_IMG_SIZE];/* acc_g: 各目标像素 G 通道累加器 */
    uint32_t       acc_b[AVATAR_IMG_SIZE * AVATAR_IMG_SIZE];/* acc_b: 各目标像素 B 通道累加器 */
    uint32_t       acc_cnt[AVATAR_IMG_SIZE * AVATAR_IMG_SIZE];/* acc_cnt: 落入各目标像素的源像素采样计数 */
} jpg_stream_ctx_t;

/**
 * @brief  TJpgDec 输入流读取回调，从内存缓冲区顺序拷贝或跳过字节
 * @param  jd     TJpgDec 解码器句柄
 * @param  buff   目标输出缓冲区（为 NULL 时仅前移读指针跳过数据）
 * @param  nbyte  请求读取的字节数
 * @return 实际读取或跳过的字节数
 */
static size_t jpg_in_cb(JDEC *jd, uint8_t *buff, size_t nbyte)
{
    jpg_stream_ctx_t *ctx = (jpg_stream_ctx_t *)jd->device;
    size_t rem = ctx->len - ctx->pos; /* rem: 剩余可读字节数 */
    if (nbyte > rem) nbyte = rem;
    if (buff && nbyte > 0) {
        memcpy(buff, ctx->data + ctx->pos, nbyte);
    }
    ctx->pos += nbyte;
    return nbyte;
}

/**
 * @brief  TJpgDec MCU 块输出回调，边解码边将裁剪区内像素累加至 64x64 网格
 * @param  jd      TJpgDec 解码器句柄
 * @param  bitmap  当前解出的 RGB888 矩形块像素数据
 * @param  rect    当前块在原图中的坐标范围
 * @return 1 表示继续解码后续块
 */
static int jpg_out_cb(JDEC *jd, void *bitmap, JRECT *rect)
{
    jpg_stream_ctx_t *ctx = (jpg_stream_ctx_t *)jd->device;
    const uint8_t *src = (const uint8_t *)bitmap;
    int bw = rect->right - rect->left + 1; /* bw: 当前输出块宽度（像素） */

    for (int y = rect->top; y <= rect->bottom; y++) {
        if (y < ctx->oy || y >= ctx->oy + ctx->side) continue;
        int dy = (int)(((int64_t)(y - ctx->oy) * AVATAR_IMG_SIZE) / ctx->side);
        if (dy < 0 || dy >= AVATAR_IMG_SIZE) continue;

        for (int x = rect->left; x <= rect->right; x++) {
            if (x < ctx->ox || x >= ctx->ox + ctx->side) continue;
            int dx = (int)(((int64_t)(x - ctx->ox) * AVATAR_IMG_SIZE) / ctx->side);
            if (dx < 0 || dx >= AVATAR_IMG_SIZE) continue;

            const uint8_t *px = src + ((y - rect->top) * bw + (x - rect->left)) * 3;
            int idx = dy * AVATAR_IMG_SIZE + dx;
            ctx->acc_r[idx] += px[0];
            ctx->acc_g[idx] += px[1];
            ctx->acc_b[idx] += px[2];
            ctx->acc_cnt[idx]++;
        }
    }
    return 1;
}

/**
 * @brief  使用 TJpgDec 流式解码 Baseline JPEG 并缩放输出 64x64 BGRA8888 位图
 * @param  data  JPEG 压缩数据缓冲区
 * @param  len   数据字节长度
 * @param  dst   输出 64x64 BGRA8888 缓冲区
 * @return 0 解码成功；-1 内存不足或格式不支持
 */
static int decode_jpeg_to_bgra64(const uint8_t *data, size_t len, uint8_t *dst)
{
    jpg_stream_ctx_t *ctx = (jpg_stream_ctx_t *)calloc(1, sizeof(jpg_stream_ctx_t));
    void *work = malloc(4096); /* work: TJpgDec 内部工作区缓冲区（4KB） */
    if (!ctx || !work) { free(ctx); free(work); return -1; }

    ctx->data = data;
    ctx->len  = len;
    ctx->pos  = 0;

    JDEC jdec;
    if (jd_prepare(&jdec, jpg_in_cb, work, 4096, ctx) != JDR_OK) {
        free(work); free(ctx);
        return -1;
    }

    int w = jdec.width;
    int h = jdec.height;
    ctx->side = (w < h) ? w : h;
    if (ctx->side <= 0) { free(work); free(ctx); return -1; }
    ctx->ox = (w - ctx->side) / 2;
    ctx->oy = (h - ctx->side) / 2;

    if (jd_decomp(&jdec, jpg_out_cb, 0) != JDR_OK) {
        free(work); free(ctx);
        return -1;
    }

    /* 输出 64x64 BGRA8888；原图边长小于 64px 时向左/向上邻近采样补齐空洞像素 */
    for (int y = 0; y < AVATAR_IMG_SIZE; y++) {
        for (int x = 0; x < AVATAR_IMG_SIZE; x++) {
            int idx = y * AVATAR_IMG_SIZE + x;
            uint32_t cnt = ctx->acc_cnt[idx];
            if (cnt == 0) {
                int ny = y, nx = x;
                while (nx > 0 && ctx->acc_cnt[ny * AVATAR_IMG_SIZE + nx] == 0) nx--;
                while (ny > 0 && ctx->acc_cnt[ny * AVATAR_IMG_SIZE + nx] == 0) ny--;
                idx = ny * AVATAR_IMG_SIZE + nx;
                cnt = ctx->acc_cnt[idx];
            }
            uint8_t *out = &dst[(y * AVATAR_IMG_SIZE + x) * 4];
            if (cnt > 0) {
                out[0] = (uint8_t)(ctx->acc_b[idx] / cnt);
                out[1] = (uint8_t)(ctx->acc_g[idx] / cnt);
                out[2] = (uint8_t)(ctx->acc_r[idx] / cnt);
                out[3] = 255;
            } else {
                out[0] = out[1] = out[2] = 0; out[3] = 255;
            }
        }
    }

    free(work);
    free(ctx);
    return 0;
}

/**
 * @brief  按小端字节序从字节指针读取 32 位无符号整数（用于解析 BMP 头字段）
 * @param  p  至少 4 字节可读的缓冲区指针
 * @return 解析得到的 uint32_t 数值
 */
static uint32_t rd_u32_le(const uint8_t *p)
{
    return (uint32_t)p[0] | ((uint32_t)p[1] << 8) | ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24);
}

/**
 * @brief  按小端字节序从字节指针读取 16 位无符号整数（用于解析 BMP 头字段）
 * @param  p  至少 2 字节可读的缓冲区指针
 * @return 解析得到的 uint16_t 数值
 */
static uint16_t rd_u16_le(const uint8_t *p)
{
    return (uint16_t)p[0] | ((uint16_t)p[1] << 8);
}

/**
 * @brief  解码无压缩 24/32 位 BMP 图像并缩放输出为 64x64 BGRA8888 位图
 * @param  data  BMP 文件内容缓冲区
 * @param  len   文件字节总长度
 * @param  dst   输出 64x64 BGRA8888 缓冲区
 * @return 0 解码成功；-1 头部非法、格式不支持或内存不足
 */
static int decode_bmp_to_bgra64(const uint8_t *data, size_t len, uint8_t *dst)
{
    if (len < 54 || data[0] != 'B' || data[1] != 'M') return -1;
    uint32_t off = rd_u32_le(data + 10);       /* off: 像素数据区相对文件头偏移 */
    int32_t  w   = (int32_t)rd_u32_le(data + 18); /* w: 图像宽度（像素） */
    int32_t  h   = (int32_t)rd_u32_le(data + 22); /* h: 图像高度（正数倒序，负数自顶向下） */
    uint16_t bpp = rd_u16_le(data + 28);       /* bpp: 每像素位数（仅支持 24/32） */
    uint32_t cmp = rd_u32_le(data + 30);       /* cmp: 压缩方式（仅支持 BI_RGB = 0） */
    if (cmp != 0 || (bpp != 24 && bpp != 32) || w <= 0 || h == 0 || w > 4096 || abs(h) > 4096) {
        return -1;
    }
    bool top_down = (h < 0);
    int ah = abs(h);                           /* ah: 图像绝对高度 */
    /* BMP 每行像素数据按 4 字节边界对齐 */
    size_t row_stride = (((size_t)w * (bpp / 8)) + 3) & ~(size_t)3;
    if (off + row_stride * (size_t)ah > len) return -1;

    uint8_t *rgba = (uint8_t *)malloc((size_t)w * (size_t)ah * 4);
    if (!rgba) return -1;

    for (int y = 0; y < ah; y++) {
        int src_y = top_down ? y : (ah - 1 - y);
        const uint8_t *row = data + off + (size_t)src_y * row_stride;
        for (int x = 0; x < w; x++) {
            uint8_t *o = &rgba[(y * w + x) * 4];
            if (bpp == 24) {
                o[0] = row[x * 3 + 2]; o[1] = row[x * 3 + 1]; o[2] = row[x * 3 + 0]; o[3] = 255;
            } else {
                o[0] = row[x * 4 + 2]; o[1] = row[x * 4 + 1]; o[2] = row[x * 4 + 0]; o[3] = row[x * 4 + 3];
            }
        }
    }
    resample_rgba_to_bgra64(rgba, w, ah, dst);
    free(rgba);
    return 0;
}

/**
 * @brief  从磁盘读取定长 64x64 BGRA8888 原始头像文件
 * @param  path  原始位图文件路径
 * @param  dst   目标像素缓冲区（容量须不小于 16384 字节）
 * @return true 完整读取成功；false 文件不存在或长度不匹配
 */
static bool load_raw_file(const char *path, uint8_t *dst)
{
    int fd = open(path, O_RDONLY);
    if (fd < 0) return false;
    ssize_t n = read(fd, dst, AVATAR_IMG_SIZE * AVATAR_IMG_SIZE * 4);
    close(fd);
    return (n == (ssize_t)(AVATAR_IMG_SIZE * AVATAR_IMG_SIZE * 4));
}

/**
 * @brief  将自定义头像原始像素双份持久化至 logs/ 与 assets/avatars/ 目录
 * @param  slot  目标头像槽位编号
 * @param  buf   64x64 BGRA8888 像素缓冲区
 */
static void save_custom_raw(uint8_t slot, const uint8_t *buf)
{
    char p1[128], p2[128];
    mkdir("logs", 0755);
    snprintf(p1, sizeof(p1), "logs/avatar_%u.raw", slot);
    int fd = open(p1, O_WRONLY | O_CREAT | O_TRUNC, 0644);
    if (fd >= 0) {
        ssize_t n = write(fd, buf, AVATAR_IMG_SIZE * AVATAR_IMG_SIZE * 4);
        (void)n;
        close(fd);
    }

    mkdir("assets", 0755);
    mkdir("assets/avatars", 0755);
    snprintf(p2, sizeof(p2), "assets/avatars/avatar_%u.raw", slot);
    fd = open(p2, O_WRONLY | O_CREAT | O_TRUNC, 0644);
    if (fd >= 0) {
        ssize_t n = write(fd, buf, AVATAR_IMG_SIZE * AVATAR_IMG_SIZE * 4);
        (void)n;
        close(fd);
    }
}

/**
 * @brief  初始化 8 个头像槽位：优先加载本地持久化自定义文件，否则程序化绘制默认卡通头像
 */
void avatar_assets_init(void)
{
    if (g_inited) return;

    int custom_cnt = 0; /* custom_cnt: 成功加载的自定义头像数量 */
    for (int i = 0; i < AVATAR_IMG_COUNT; i++) {
        memset(g_bufs[i], 0, sizeof(g_bufs[i]));
        g_is_custom[i] = false;

        char p_log[128], p_asset[128];
        snprintf(p_log, sizeof(p_log), "logs/avatar_%d.raw", i);
        snprintf(p_asset, sizeof(p_asset), "assets/avatars/avatar_%d.raw", i);

        if (load_raw_file(p_log, g_bufs[i]) || load_raw_file(p_asset, g_bufs[i])) {
            g_is_custom[i] = true;
            custom_cnt++;
        } else {
            render_builtin_avatar(i, g_bufs[i]);
        }

        g_dscs[i].header.magic  = LV_IMAGE_HEADER_MAGIC;
        g_dscs[i].header.cf     = LV_COLOR_FORMAT_ARGB8888;
        g_dscs[i].header.flags  = 0;
        g_dscs[i].header.w      = AVATAR_IMG_SIZE;
        g_dscs[i].header.h      = AVATAR_IMG_SIZE;
        g_dscs[i].header.stride = AVATAR_IMG_SIZE * 4;
        g_dscs[i].data_size     = sizeof(g_bufs[i]);
        g_dscs[i].data          = g_bufs[i];
    }

    g_inited = true;
    LOG_I("[Avatar] 8 款 64x64 图片头像资源初始化完成（含 %d 款本地上传自定义头像）", custom_cnt);
}

/**
 * @brief  按文件魔数识别并解码本地图片（RAW/PNG/JPEG/BMP），覆盖指定槽位并持久化
 * @param  slot_id    目标头像槽位编号
 * @param  file_path  源图片文件路径
 * @param  err_buf    错误描述输出缓冲区（可为 NULL）
 * @param  err_sz     错误缓冲区大小
 * @return 0 导入成功；-1 路径无效、读取失败或解码失败
 */
int avatar_assets_import_file(uint8_t slot_id, const char *file_path, char *err_buf, size_t err_sz)
{
    if (!g_inited) avatar_assets_init();
    uint8_t slot = slot_id % AVATAR_IMG_COUNT;

    if (!file_path || file_path[0] == '\0') {
        if (err_buf) snprintf(err_buf, err_sz, "图片路径不能为空");
        return -1;
    }

    size_t flen = 0; /* flen: 源文件总字节数 */
    uint8_t *fdata = read_file_all(file_path, &flen); /* fdata: 源文件完整内容缓冲区 */
    if (!fdata) {
        if (err_buf) snprintf(err_buf, err_sz, "无法读取文件（不存在或超过 16MB）");
        return -1;
    }

    uint8_t tmp[AVATAR_IMG_SIZE * AVATAR_IMG_SIZE * 4]; /* tmp: 解码后的 64x64 BGRA8888 临时像素缓冲区 */
    int rc = -1;                                        /* rc: 解码结果码（0 表示成功） */

    if (flen == sizeof(tmp)) {
        /* 原始 64x64 BGRA8888 位图直拷 */
        memcpy(tmp, fdata, sizeof(tmp));
        rc = 0;
    } else if (flen >= 8 && fdata[0] == 0x89 && fdata[1] == 'P' && fdata[2] == 'N' && fdata[3] == 'G') {
        /* PNG 格式通过 LVGL 内置 lodepng 解码 */
        unsigned char *rgba = NULL;
        unsigned w = 0, h = 0;
        unsigned err = lodepng_decode32(&rgba, &w, &h, fdata, flen);
        if (err == 0 && rgba && w > 0 && h > 0) {
            resample_rgba_to_bgra64(rgba, (int)w, (int)h, tmp);
            lv_free(rgba);
            rc = 0;
        } else {
            if (rgba) lv_free(rgba);
            if (err_buf) snprintf(err_buf, err_sz, "PNG 解码失败 (code=%u)", err);
        }
    } else if (flen >= 3 && fdata[0] == 0xFF && fdata[1] == 0xD8) {
        /* JPEG 格式通过 TJpgDec 流式解码 */
        rc = decode_jpeg_to_bgra64(fdata, flen, tmp);
        if (rc != 0 && err_buf) snprintf(err_buf, err_sz, "JPEG 解码失败（请使用标准 Baseline JPG）");
    } else if (flen >= 54 && fdata[0] == 'B' && fdata[1] == 'M') {
        /* BMP 格式解码 */
        rc = decode_bmp_to_bgra64(fdata, flen, tmp);
        if (rc != 0 && err_buf) snprintf(err_buf, err_sz, "BMP 解码失败（仅支持 24/32 位无压缩 BMP）");
    } else {
        if (err_buf) snprintf(err_buf, err_sz, "不支持的图片格式（支持 JPG/PNG/BMP/RAW）");
    }

    free(fdata);
    if (rc != 0) return -1;

    memcpy(g_bufs[slot], tmp, sizeof(tmp));
    g_is_custom[slot] = true;
    save_custom_raw(slot, g_bufs[slot]);

    /* 像素缓冲区原地更新后标记当前活跃屏幕失效，使所有引用该描述符的头像控件即时刷新 */
    if (lv_screen_active()) lv_obj_invalidate(lv_screen_active());

    LOG_I("[Avatar] 成功导入本地图片到头像槽 #%u: %s", slot, file_path);
    return 0;
}

/**
 * @brief  删除指定槽位的自定义头像文件并重新绘制默认卡通位图
 * @param  slot_id  目标头像槽位编号
 */
void avatar_assets_reset_builtin(uint8_t slot_id)
{
    if (!g_inited) avatar_assets_init();
    uint8_t slot = slot_id % AVATAR_IMG_COUNT;
    char p1[128], p2[128];
    snprintf(p1, sizeof(p1), "logs/avatar_%u.raw", slot);
    snprintf(p2, sizeof(p2), "assets/avatars/avatar_%u.raw", slot);
    unlink(p1);
    unlink(p2);

    render_builtin_avatar(slot, g_bufs[slot]);
    g_is_custom[slot] = false;
    if (lv_screen_active()) lv_obj_invalidate(lv_screen_active());
    LOG_I("[Avatar] 已恢复头像槽 #%u 为默认卡通形象 (%s)", slot, g_avatar_names[slot]);
}

/**
 * @brief  扫描本地目录下可导入的图片文件并填充条目列表
 * @param  dir_path   待扫描目录路径
 * @param  out        输出条目数组
 * @param  max_count  数组容量上限
 * @return 实际扫描到的常规图片文件数量
 */
int avatar_assets_scan_dir(const char *dir_path, avatar_file_item_t *out, int max_count)
{
    if (!dir_path || !out || max_count <= 0) return 0;
    DIR *dp = opendir(dir_path);
    if (!dp) return 0;

    int cnt = 0; /* cnt: 已收集的有效图片文件计数 */
    struct dirent *ent;
    while ((ent = readdir(dp)) != NULL && cnt < max_count) {
        if (ent->d_name[0] == '.') continue;
        if (!has_img_ext(ent->d_name)) continue;

        char full[256]; /* full: 拼接后的文件完整路径 */
        snprintf(full, sizeof(full), "%.140s/%.100s", dir_path, ent->d_name);
        struct stat st;
        if (stat(full, &st) != 0 || !S_ISREG(st.st_mode)) continue;

        avatar_file_item_t *it = &out[cnt++];
        memset(it, 0, sizeof(*it));
        snprintf(it->path, sizeof(it->path), "%s", full);
        snprintf(it->name, sizeof(it->name), "%.90s", ent->d_name);
        it->size_kb = (uint32_t)((st.st_size + 1023) / 1024);
    }
    closedir(dp);
    return cnt;
}

/**
 * @brief  获取指定编号头像槽位对应的 LVGL 图像描述符（惰性初始化）
 * @param  avatar_id  头像槽位编号
 * @return 对应槽位的 lv_image_dsc_t 只读指针
 */
const lv_image_dsc_t *avatar_get_dsc(uint8_t avatar_id)
{
    if (!g_inited) avatar_assets_init();
    return &g_dscs[avatar_id % AVATAR_IMG_COUNT];
}

/**
 * @brief  获取指定编号头像槽位的显示名称
 * @param  avatar_id  头像槽位编号
 * @return 自定义槽位返回 "本地照片"，内置槽位返回对应卡通名称
 */
const char *avatar_get_name(uint8_t avatar_id)
{
    uint8_t slot = avatar_id % AVATAR_IMG_COUNT;
    return g_is_custom[slot] ? "本地照片" : g_avatar_names[slot];
}

/**
 * @brief  判断指定槽位当前是否处于自定义本地图片状态
 * @param  avatar_id  头像槽位编号
 * @return true 已导入自定义图片；false 使用内置默认位图
 */
bool avatar_assets_is_custom(uint8_t avatar_id)
{
    return g_is_custom[avatar_id % AVATAR_IMG_COUNT];
}

/**
 * @brief  创建圆形裁剪容器并内嵌自适应缩放的头像图像控件
 * @param  parent      父容器对象指针
 * @param  avatar_id   头像槽位编号
 * @param  display_px  圆形容器外框直径（像素）
 * @return 圆形头像容器对象指针
 */
lv_obj_t *avatar_widget_create(lv_obj_t *parent, uint8_t avatar_id, int display_px)
{
    if (!g_inited) avatar_assets_init();

    lv_obj_t *box = lv_obj_create(parent); /* box: 圆形裁剪与边框外框容器 */
    lv_obj_set_size(box, display_px, display_px);
    lv_obj_set_style_radius(box, LV_RADIUS_CIRCLE, 0);
    lv_obj_set_style_clip_corner(box, true, 0);
    lv_obj_set_style_pad_all(box, 0, 0);
    lv_obj_set_style_border_width(box, 2, 0);
    lv_obj_set_style_border_color(box, lv_color_hex(0xCBD5E1), 0);
    lv_obj_set_scrollable(box, false);

    lv_obj_t *img = lv_image_create(box); /* img: 内嵌 64x64 头像图像子控件 */
    lv_image_set_src(img, avatar_get_dsc(avatar_id));
    /* 按目标直径计算 LVGL 缩放因子（256 对应 1.0x），下限钳位为 64（0.25x） */
    uint32_t scale = (uint32_t)((display_px * 256) / AVATAR_IMG_SIZE);
    if (scale < 64) scale = 64;
    lv_image_set_scale(img, scale);
    lv_obj_center(img);
    lv_obj_set_clickable(img, false);

    return box;
}

/**
 * @brief  动态切换已有圆形头像控件绑定的头像槽位并刷新显示
 * @param  avatar_box  头像容器对象指针
 * @param  avatar_id   目标头像槽位编号
 */
void avatar_widget_set_id(lv_obj_t *avatar_box, uint8_t avatar_id)
{
    if (!avatar_box) return;
    lv_obj_t *img = lv_obj_get_child(avatar_box, 0);
    if (img) {
        lv_image_set_src(img, avatar_get_dsc(avatar_id));
        lv_obj_invalidate(img);
    }
}
