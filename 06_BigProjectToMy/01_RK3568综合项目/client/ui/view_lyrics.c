/**
 * @file    view_lyrics.c
 * @brief   Apple Music 风格全屏沉浸式音乐歌词视图实现
 * @details 1. 通过 lrc_parser（POSIX C 正则）解析曲目同名 .lrc 文件（元信息与时间戳歌词）；
 *          2. 支持自动加载曲目同名 JPG/PNG/BMP 专辑封面，并实时降采样模糊生成 1024x600 氛围光晕背景；
 *             无封面图片时按曲目氛围色板程序化绘制黑胶唱片封面与暖红/暮蓝/松绿/霓虹多光球模糊背景；
 *          3. 右侧歌词区支持前奏 "..." 指示、当前行大号纯白高亮、邻行按距离递减透明度的景深层次、
 *             平滑居中滚动动画及用户手动滑动防冲突保护。
 */

#include "view_lyrics.h"

#include <fcntl.h>
#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

#include "log.h"
#include "lvgl.h"
#include "media/lrc_parser.h"
#include "src/libs/lodepng/lodepng.h"
#include "src/libs/tjpgd/tjpgd.h"
#include "storage/font_loader.h"
#include "ui_anim.h"
#include "ui_manager.h"

/* 专辑封面与氛围模糊背景离屏位图分辨率（BGRA8888 / LV_COLOR_FORMAT_ARGB8888） */
#define LYR_COVER_W   240
#define LYR_COVER_H   240
#define LYR_BG_W      128
#define LYR_BG_H      75
#define LYR_PANEL_H   544

/* 静态位图缓存与 LVGL 图像描述符 */
static uint8_t        g_cover_buf[LYR_COVER_W * LYR_COVER_H * 4]; /* g_cover_buf: 240x240 专辑封面像素缓冲区 */
static lv_image_dsc_t g_cover_dsc;                                /* g_cover_dsc: 绑定至 g_cover_buf 的 LVGL 描述符 */
static uint8_t        g_bg_buf[LYR_BG_W * LYR_BG_H * 4];          /* g_bg_buf: 128x75 模糊氛围背景像素缓冲区 */
static lv_image_dsc_t g_bg_dsc;                                   /* g_bg_dsc: 绑定至 g_bg_buf 的 LVGL 描述符 */

/* 歌词解析与同步状态 */
static view_lyrics_callbacks_t g_cbs;
static lrc_doc_t               g_lrc_doc;
static bool                    g_has_lrc          = false;
static char                    g_lrc_path[300]    = {0};
static char                    g_track_name[128]  = "暂无歌曲";
static char                    g_track_file[128]  = "";
static int                     g_track_dur_sec    = 0;
static int                     g_track_idx        = 0;
static int                     g_active_line      = -2;  /* -2=未初始化, -1=前奏点, >=0=当前行下标 */
static bool                    g_favorited        = false;
static uint32_t                g_user_scroll_tick = 0;   /* 用户手动滑动后的暂停自动滚屏截止 tick */
static bool                    g_inited           = false;
static lv_timer_t             *g_sync_timer       = NULL;

/* LVGL 控件句柄 */
static lv_obj_t *g_overlay       = NULL;
static lv_obj_t *g_bg_img        = NULL;
static lv_obj_t *g_cover_img     = NULL;
static lv_obj_t *g_title_lbl     = NULL;
static lv_obj_t *g_sub_lbl       = NULL;
static lv_obj_t *g_fav_lbl       = NULL;
static lv_obj_t *g_prog_slider   = NULL;
static lv_obj_t *g_t_cur_lbl     = NULL;
static lv_obj_t *g_t_rem_lbl     = NULL;
static lv_obj_t *g_btn_shuffle   = NULL;
static lv_obj_t *g_lbl_shuffle   = NULL;
static lv_obj_t *g_lbl_play      = NULL;
static lv_obj_t *g_btn_loop      = NULL;
static lv_obj_t *g_lbl_loop      = NULL;
static lv_obj_t *g_vol_slider    = NULL;
static lv_obj_t *g_vol_low_lbl   = NULL;
static lv_obj_t *g_lyr_scroll    = NULL;
static lv_obj_t *g_dots_lbl      = NULL;
static lv_obj_t *g_line_lbls[LRC_MAX_LINES];

/**
 * @brief  内置氛围配色预设（首套高度还原参考图的暖红焦糖渐变氛围）
 */
typedef struct {
    uint32_t c_tl;     /* 左上主光晕 RGB */
    uint32_t c_mid;    /* 中央深色基底 RGB */
    uint32_t c_br;     /* 右下暖色光晕 RGB */
    uint32_t c_accent; /* 唱片高光与点缀色 RGB */
} ambient_palette_t;

static const ambient_palette_t g_palettes[] = {
    /* 0: 暖红焦糖（对应参考图氛围） */
    { .c_tl = 0x7A1C12, .c_mid = 0x3C120A, .c_br = 0xB8561A, .c_accent = 0xF59E0B },
    /* 1: 暮夜霓虹蓝紫 */
    { .c_tl = 0x1A2A5E, .c_mid = 0x10132A, .c_br = 0x6E2C5E, .c_accent = 0x38BDF8 },
    /* 2: 苍松暖金青碧 */
    { .c_tl = 0x164238, .c_mid = 0x0C1F1D, .c_br = 0x7D541E, .c_accent = 0x34D399 },
    /* 3: 绯樱暗紫暮色 */
    { .c_tl = 0x5E183D, .c_mid = 0x240C24, .c_br = 0x9E3E22, .c_accent = 0xF472B6 },
};

/* ==================== 像素绘制、图片解码与高斯近似模糊 ==================== */

static inline uint8_t clamp_u8(int v)
{
    if (v < 0) return 0;
    if (v > 255) return 255;
    return (uint8_t)v;
}

static void put_bgra_alpha(uint8_t *buf, int bw, int bh, int x, int y, uint32_t rgb, uint8_t a)
{
    if (x < 0 || x >= bw || y < 0 || y >= bh || a == 0) return;
    uint8_t *p = &buf[(y * bw + x) * 4];
    uint8_t r = (uint8_t)((rgb >> 16) & 0xFF);
    uint8_t g = (uint8_t)((rgb >> 8) & 0xFF);
    uint8_t b = (uint8_t)(rgb & 0xFF);
    if (a == 255) {
        p[0] = b; p[1] = g; p[2] = r; p[3] = 255;
    } else {
        int ia = 255 - a;
        p[0] = (uint8_t)((b * a + p[0] * ia) / 255);
        p[1] = (uint8_t)((g * a + p[1] * ia) / 255);
        p[2] = (uint8_t)((r * a + p[2] * ia) / 255);
        p[3] = 255;
    }
}

/**
 * @brief  对 BGRA8888 图像执行可分离式盒式模糊（多遍近似高斯模糊，极低开销）
 * @param  buf     图像缓冲区
 * @param  w       图像宽度
 * @param  h       图像高度
 * @param  radius  模糊半径（像素）
 * @param  passes  重复遍数
 */
static void box_blur_bgra(uint8_t *buf, int w, int h, int radius, int passes)
{
    uint8_t *tmp = (uint8_t *)malloc((size_t)w * (size_t)h * 4);
    if (!tmp) return;

    for (int pass = 0; pass < passes; pass++) {
        /* 水平模糊 */
        for (int y = 0; y < h; y++) {
            for (int x = 0; x < w; x++) {
                int sb = 0, sg = 0, sr = 0, cnt = 0;
                int x0 = x - radius; if (x0 < 0) x0 = 0;
                int x1 = x + radius; if (x1 >= w) x1 = w - 1;
                for (int k = x0; k <= x1; k++) {
                    const uint8_t *p = &buf[(y * w + k) * 4];
                    sb += p[0]; sg += p[1]; sr += p[2];
                    cnt++;
                }
                uint8_t *o = &tmp[(y * w + x) * 4];
                o[0] = (uint8_t)(sb / cnt);
                o[1] = (uint8_t)(sg / cnt);
                o[2] = (uint8_t)(sr / cnt);
                o[3] = 255;
            }
        }
        /* 垂直模糊 */
        for (int y = 0; y < h; y++) {
            for (int x = 0; x < w; x++) {
                int sb = 0, sg = 0, sr = 0, cnt = 0;
                int y0 = y - radius; if (y0 < 0) y0 = 0;
                int y1 = y + radius; if (y1 >= h) y1 = h - 1;
                for (int k = y0; k <= y1; k++) {
                    const uint8_t *p = &tmp[(k * w + x) * 4];
                    sb += p[0]; sg += p[1]; sr += p[2];
                    cnt++;
                }
                uint8_t *o = &buf[(y * w + x) * 4];
                o[0] = (uint8_t)(sb / cnt);
                o[1] = (uint8_t)(sg / cnt);
                o[2] = (uint8_t)(sr / cnt);
                o[3] = 255;
            }
        }
    }
    free(tmp);
}

/**
 * @brief  从 240x240 封面图像提取柔和暗化模糊背景至 128x75 氛围画布
 */
static void build_ambient_bg_from_cover(void)
{
    for (int y = 0; y < LYR_BG_H; y++) {
        int sy = (y * LYR_COVER_H) / LYR_BG_H;
        for (int x = 0; x < LYR_BG_W; x++) {
            int sx = (x * LYR_COVER_W) / LYR_BG_W;
            const uint8_t *s = &g_cover_buf[(sy * LYR_COVER_W + sx) * 4];
            /* 轻微压暗并增加暗角，确保白色歌词具备高对比度 */
            float nx = (float)x / (float)(LYR_BG_W - 1) - 0.5f;
            float ny = (float)y / (float)(LYR_BG_H - 1) - 0.5f;
            float vig = 1.0f - 0.42f * (nx * nx + ny * ny);
            float scale = 0.50f * vig;

            uint8_t *d = &g_bg_buf[(y * LYR_BG_W + x) * 4];
            d[0] = clamp_u8((int)(s[0] * scale) + 6);
            d[1] = clamp_u8((int)(s[1] * scale) + 6);
            d[2] = clamp_u8((int)(s[2] * scale) + 10);
            d[3] = 255;
        }
    }
    box_blur_bgra(g_bg_buf, LYR_BG_W, LYR_BG_H, 8, 3);
}

/**
 * @brief  按预设氛围色板程序化绘制多光球渐变背景与精致唱片封面
 * @param  palette_idx  氛围色板索引
 */
static void render_procedural_artwork(int palette_idx)
{
    const ambient_palette_t *pal = &g_palettes[palette_idx % (int)(sizeof(g_palettes) / sizeof(g_palettes[0]))];
    int r_tl = (pal->c_tl >> 16) & 0xFF, g_tl = (pal->c_tl >> 8) & 0xFF, b_tl = pal->c_tl & 0xFF;
    int r_md = (pal->c_mid >> 16) & 0xFF, g_md = (pal->c_mid >> 8) & 0xFF, b_md = pal->c_mid & 0xFF;
    int r_br = (pal->c_br >> 16) & 0xFF, g_br = (pal->c_br >> 8) & 0xFF, b_br = pal->c_br & 0xFF;
    int r_ac = (pal->c_accent >> 16) & 0xFF, g_ac = (pal->c_accent >> 8) & 0xFF, b_ac = pal->c_accent & 0xFF;

    /* 1. 绘制 128x75 多光球氛围网格模糊背景（类似 Apple Music 动态光晕） */
    for (int y = 0; y < LYR_BG_H; y++) {
        float fy = (float)y / (float)(LYR_BG_H - 1);
        for (int x = 0; x < LYR_BG_W; x++) {
            float fx = (float)x / (float)(LYR_BG_W - 1);

            /* 三个柔和径向光球：左上暖光、右下主光晕、中右偏下歌词辉光 */
            float d1 = (fx - 0.14f) * (fx - 0.14f) + (fy - 0.18f) * (fy - 0.18f);
            float d2 = (fx - 0.86f) * (fx - 0.86f) + (fy - 0.82f) * (fy - 0.82f);
            float d3 = (fx - 0.62f) * (fx - 0.62f) + (fy - 0.56f) * (fy - 0.56f);

            float w1 = expf(-d1 * 3.8f);
            float w2 = expf(-d2 * 3.2f);
            float w3 = expf(-d3 * 4.5f) * 0.48f;

            float r = r_md + (r_tl - r_md) * w1 + (r_br - r_md) * w2 + (r_br - r_md) * w3;
            float g = g_md + (g_tl - g_md) * w1 + (g_br - g_md) * w2 + (g_br - g_md) * w3;
            float b = b_md + (b_tl - b_md) * w1 + (b_br - b_md) * w2 + (b_br - b_md) * w3;

            uint8_t *o = &g_bg_buf[(y * LYR_BG_W + x) * 4];
            o[0] = clamp_u8((int)b);
            o[1] = clamp_u8((int)g);
            o[2] = clamp_u8((int)r);
            o[3] = 255;
        }
    }
    box_blur_bgra(g_bg_buf, LYR_BG_W, LYR_BG_H, 5, 2);

    /* 2. 绘制 240x240 现代质感黑胶唱片专辑封面 */
    float cx = LYR_COVER_W * 0.5f;
    float cy = LYR_COVER_H * 0.5f;
    for (int y = 0; y < LYR_COVER_H; y++) {
        float fy = (float)y / (float)(LYR_COVER_H - 1);
        for (int x = 0; x < LYR_COVER_W; x++) {
            float fx = (float)x / (float)(LYR_COVER_W - 1);
            float diag = 0.55f * fx + 0.45f * fy;
            float r = r_tl * (1.0f - diag) + r_br * diag + 18.0f * (1.0f - fy);
            float g = g_tl * (1.0f - diag) + g_br * diag + 12.0f * (1.0f - fy);
            float b = b_tl * (1.0f - diag) + b_br * diag + 8.0f * (1.0f - fy);

            /* 唱片中心黑胶纹路与抗锯齿边缘 */
            float dx = x - cx;
            float dy = y - cy;
            float dist = sqrtf(dx * dx + dy * dy);
            if (dist < 95.5f) {
                float angle = atan2f(dy, dx);
                float sheen = powf(fabsf(cosf(angle - 0.78f)), 6.0f) * 38.0f;
                float groove = (sinf(dist * 1.45f) > 0.25f) ? 8.0f : -4.0f;
                float vr = 22.0f + sheen + groove + r_tl * 0.10f;
                float vg = 20.0f + sheen + groove + g_tl * 0.10f;
                float vb = 22.0f + sheen + groove + b_tl * 0.10f;

                if (dist <= 34.5f && dist > 11.0f) {
                    /* 中央彩印唱片标签圆盘（带边缘抗锯齿） */
                    float t = (dist - 11.0f) / 23.0f;
                    float lr = r_ac * (1.0f - t * 0.35f) + r_br * (t * 0.35f);
                    float lg = g_ac * (1.0f - t * 0.35f) + g_br * (t * 0.35f);
                    float lb = b_ac * (1.0f - t * 0.35f) + b_br * (t * 0.35f);
                    float cov = (dist > 33.5f) ? (34.5f - dist) : 1.0f;
                    vr = vr * (1.0f - cov) + lr * cov;
                    vg = vg * (1.0f - cov) + lg * cov;
                    vb = vb * (1.0f - cov) + lb * cov;
                } else if (dist <= 11.0f) {
                    /* 中心轴孔（带边缘抗锯齿） */
                    float cov = (dist > 10.0f) ? (11.0f - dist) : 1.0f;
                    float lr = r_ac, lg = g_ac, lb = b_ac;
                    vr = lr * (1.0f - cov) + 18.0f * cov;
                    vg = lg * (1.0f - cov) + 16.0f * cov;
                    vb = lb * (1.0f - cov) + 18.0f * cov;
                }

                if (dist <= 92.0f) {
                    r = vr; g = vg; b = vb;
                } else if (dist <= 93.5f) {
                    /* 暖金细边环 + 抗锯齿过渡 */
                    float rim = (93.5f - dist) / 1.5f;
                    float rr = r * 0.45f + r_ac * 0.55f;
                    float rg = g * 0.45f + g_ac * 0.55f;
                    float rb = b * 0.45f + b_ac * 0.55f;
                    r = rr * (1.0f - rim) + vr * rim;
                    g = rg * (1.0f - rim) + vg * rim;
                    b = rb * (1.0f - rim) + vb * rim;
                } else {
                    float fade = (95.5f - dist) / 2.0f;
                    float rr = r * 0.45f + r_ac * 0.55f;
                    float rg = g * 0.45f + g_ac * 0.55f;
                    float rb = b * 0.45f + b_ac * 0.55f;
                    r = r * (1.0f - fade) + rr * fade;
                    g = g * (1.0f - fade) + rg * fade;
                    b = b * (1.0f - fade) + rb * fade;
                }
            }

            uint8_t *o = &g_cover_buf[(y * LYR_COVER_W + x) * 4];
            o[0] = clamp_u8((int)b);
            o[1] = clamp_u8((int)g);
            o[2] = clamp_u8((int)r);
            o[3] = 255;
        }
    }

    /* 绘制唱片标签上的精致装饰光环 */
    for (int a = 0; a < 360; a++) {
        float rad = (float)a * 3.1415926f / 180.0f;
        int px = (int)(cx + cosf(rad) * 26.0f);
        int py = (int)(cy + sinf(rad) * 26.0f);
        put_bgra_alpha(g_cover_buf, LYR_COVER_W, LYR_COVER_H, px, py, 0xFFFFFF, 140);
    }
}

/* ---------------- 本地封面图片解码（JPEG / PNG / BMP，零外部库） ---------------- */

static uint8_t *read_cover_file(const char *path, size_t *out_len)
{
    struct stat st;
    if (stat(path, &st) != 0 || st.st_size <= 0 || st.st_size > 8 * 1024 * 1024) {
        return NULL;
    }
    int fd = open(path, O_RDONLY);
    if (fd < 0) return NULL;
    uint8_t *buf = (uint8_t *)malloc((size_t)st.st_size);
    if (!buf) { close(fd); return NULL; }
    size_t got = 0;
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

static void resample_rgba_to_cover(const uint8_t *rgba, int w, int h, uint8_t *dst)
{
    int side = (w < h) ? w : h;
    int ox = (w - side) / 2;
    int oy = (h - side) / 2;

    for (int dy = 0; dy < LYR_COVER_H; dy++) {
        float sy = oy + ((dy + 0.5f) * side / (float)LYR_COVER_H) - 0.5f;
        int y0 = (int)floorf(sy), y1 = y0 + 1;
        float fy = sy - y0;
        if (y0 < 0) { y0 = 0; fy = 0; }
        if (y1 >= h) y1 = h - 1;

        for (int dx = 0; dx < LYR_COVER_W; dx++) {
            float sx = ox + ((dx + 0.5f) * side / (float)LYR_COVER_W) - 0.5f;
            int x0 = (int)floorf(sx), x1 = x0 + 1;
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

            uint8_t *o = &dst[(dy * LYR_COVER_W + dx) * 4];
            o[2] = (uint8_t)(p00[0] * w00 + p10[0] * w10 + p01[0] * w01 + p11[0] * w11);
            o[1] = (uint8_t)(p00[1] * w00 + p10[1] * w10 + p01[1] * w01 + p11[1] * w11);
            o[0] = (uint8_t)(p00[2] * w00 + p10[2] * w10 + p01[2] * w01 + p11[2] * w11);
            o[3] = 255;
        }
    }
}

typedef struct {
    const uint8_t *data;
    size_t         len;
    size_t         pos;
    int            ox, oy, side;
    uint32_t       acc_r[LYR_COVER_W * LYR_COVER_H];
    uint32_t       acc_g[LYR_COVER_W * LYR_COVER_H];
    uint32_t       acc_b[LYR_COVER_W * LYR_COVER_H];
    uint32_t       acc_cnt[LYR_COVER_W * LYR_COVER_H];
} cover_jpg_ctx_t;

static size_t cover_jpg_in(JDEC *jd, uint8_t *buff, size_t nbyte)
{
    cover_jpg_ctx_t *ctx = (cover_jpg_ctx_t *)jd->device;
    size_t rem = ctx->len - ctx->pos;
    if (nbyte > rem) nbyte = rem;
    if (buff && nbyte > 0) memcpy(buff, ctx->data + ctx->pos, nbyte);
    ctx->pos += nbyte;
    return nbyte;
}

static int cover_jpg_out(JDEC *jd, void *bitmap, JRECT *rect)
{
    cover_jpg_ctx_t *ctx = (cover_jpg_ctx_t *)jd->device;
    const uint8_t *src = (const uint8_t *)bitmap;
    int bw = rect->right - rect->left + 1;

    for (int y = rect->top; y <= rect->bottom; y++) {
        if (y < ctx->oy || y >= ctx->oy + ctx->side) continue;
        int dy = (int)(((int64_t)(y - ctx->oy) * LYR_COVER_H) / ctx->side);
        if (dy < 0 || dy >= LYR_COVER_H) continue;
        for (int x = rect->left; x <= rect->right; x++) {
            if (x < ctx->ox || x >= ctx->ox + ctx->side) continue;
            int dx = (int)(((int64_t)(x - ctx->ox) * LYR_COVER_W) / ctx->side);
            if (dx < 0 || dx >= LYR_COVER_W) continue;
            const uint8_t *px = src + ((y - rect->top) * bw + (x - rect->left)) * 3;
            int idx = dy * LYR_COVER_W + dx;
            ctx->acc_r[idx] += px[0];
            ctx->acc_g[idx] += px[1];
            ctx->acc_b[idx] += px[2];
            ctx->acc_cnt[idx]++;
        }
    }
    return 1;
}

static bool decode_cover_jpeg(const uint8_t *data, size_t len, uint8_t *dst)
{
    cover_jpg_ctx_t *ctx = (cover_jpg_ctx_t *)calloc(1, sizeof(cover_jpg_ctx_t));
    void *work = malloc(4096);
    if (!ctx || !work) { free(ctx); free(work); return false; }

    ctx->data = data;
    ctx->len  = len;
    JDEC jdec;
    if (jd_prepare(&jdec, cover_jpg_in, work, 4096, ctx) != JDR_OK) {
        free(work); free(ctx);
        return false;
    }
    int w = jdec.width, h = jdec.height;
    ctx->side = (w < h) ? w : h;
    if (ctx->side <= 0) { free(work); free(ctx); return false; }
    ctx->ox = (w - ctx->side) / 2;
    ctx->oy = (h - ctx->side) / 2;

    if (jd_decomp(&jdec, cover_jpg_out, 0) != JDR_OK) {
        free(work); free(ctx);
        return false;
    }

    for (int y = 0; y < LYR_COVER_H; y++) {
        for (int x = 0; x < LYR_COVER_W; x++) {
            int idx = y * LYR_COVER_W + x;
            uint32_t cnt = ctx->acc_cnt[idx];
            if (cnt == 0) {
                int ny = y, nx = x;
                while (nx > 0 && ctx->acc_cnt[ny * LYR_COVER_W + nx] == 0) nx--;
                while (ny > 0 && ctx->acc_cnt[ny * LYR_COVER_W + nx] == 0) ny--;
                idx = ny * LYR_COVER_W + nx;
                cnt = ctx->acc_cnt[idx];
            }
            uint8_t *o = &dst[(y * LYR_COVER_W + x) * 4];
            if (cnt > 0) {
                o[0] = (uint8_t)(ctx->acc_b[idx] / cnt);
                o[1] = (uint8_t)(ctx->acc_g[idx] / cnt);
                o[2] = (uint8_t)(ctx->acc_r[idx] / cnt);
                o[3] = 255;
            } else {
                o[0] = o[1] = o[2] = 20; o[3] = 255;
            }
        }
    }
    free(work);
    free(ctx);
    return true;
}

/**
 * @brief  尝试加载音频同目录同名封面图（.jpg/.jpeg/.png），成功时自动提取模糊背景
 * @param  audio_path  当前音频文件路径
 * @return true 成功加载本地封面图，false 未找到或解码失败
 */
static bool try_load_track_cover_image(const char *audio_path)
{
    if (!audio_path || !audio_path[0]) return false;
    const char *dot = strrchr(audio_path, '.');
    const char *slash = strrchr(audio_path, '/');
    size_t base_len = (dot && (!slash || dot > slash))
                          ? (size_t)(dot - audio_path)
                          : strlen(audio_path);

    static const char *exts[] = { ".jpg", ".jpeg", ".png", ".JPG", ".PNG", NULL };
    char path[300];
    for (int i = 0; exts[i] != NULL; i++) {
        if (base_len + strlen(exts[i]) + 1 > sizeof(path)) continue;
        memcpy(path, audio_path, base_len);
        strcpy(path + base_len, exts[i]);
        if (access(path, R_OK) != 0) continue;

        size_t flen = 0;
        uint8_t *fdata = read_cover_file(path, &flen);
        if (!fdata) continue;

        bool ok = false;
        if (flen >= 8 && fdata[0] == 0x89 && fdata[1] == 'P' && fdata[2] == 'N' && fdata[3] == 'G') {
            unsigned char *rgba = NULL;
            unsigned w = 0, h = 0;
            if (lodepng_decode32(&rgba, &w, &h, fdata, flen) == 0 && rgba && w > 0 && h > 0) {
                resample_rgba_to_cover(rgba, (int)w, (int)h, g_cover_buf);
                ok = true;
            }
            if (rgba) lv_free(rgba);
        } else if (flen >= 3 && fdata[0] == 0xFF && fdata[1] == 0xD8) {
            ok = decode_cover_jpeg(fdata, flen, g_cover_buf);
        }
        free(fdata);

        if (ok) {
            build_ambient_bg_from_cover();
            LOG_I("[Lyrics] 已加载本地专辑封面并提取氛围背景: %s", path);
            return true;
        }
    }
    return false;
}

/* ==================== 歌词列表构建、景深样式与滚动同步 ==================== */

static void fmt_m_ss(int sec, char *buf, size_t sz, bool neg)
{
    if (sec < 0) sec = 0;
    snprintf(buf, sz, "%s%d:%02d", neg ? "-" : "", sec / 60, sec % 60);
}

/**
 * @brief  按行距应用 Apple Music 风格视觉景深（当前行纯白大字，远行渐弱融入背景）
 * @param  active_idx  当前高亮歌词下标（-1 表示前奏 "..." 状态）
 * @param  animate     是否启用平滑居中滚动动画
 */
static void apply_lyrics_focus(int active_idx, bool animate)
{
    if (!g_lyr_scroll) return;

    /* 1. 更新顶部前奏省略号指示器样式 */
    if (g_dots_lbl) {
        if (active_idx < 0) {
            lv_obj_set_style_text_color(g_dots_lbl, lv_color_hex(0xFFFFFF), 0);
            lv_obj_set_style_text_opa(g_dots_lbl, LV_OPA_COVER, 0);
        } else {
            lv_obj_set_style_text_color(g_dots_lbl, lv_color_hex(0xE8CFC2), 0);
            lv_obj_set_style_text_opa(g_dots_lbl, LV_OPA_20, 0);
        }
    }

    /* 2. 按各行与当前激活行的距离分层设置字号、亮度与不透明度 */
    if (g_has_lrc && g_lrc_doc.line_count > 0) {
        for (int i = 0; i < g_lrc_doc.line_count; i++) {
            lv_obj_t *lbl = g_line_lbls[i];
            if (!lbl) continue;

            int dist = (active_idx < 0) ? (i + 1) : abs(i - active_idx);
            if (dist == 0) {
                lv_obj_set_style_text_font(lbl, font_zh_28(), 0);
                lv_obj_set_style_text_color(lbl, lv_color_hex(0xFFFFFF), 0);
                lv_obj_set_style_text_opa(lbl, LV_OPA_COVER, 0);
            } else if (dist == 1) {
                lv_obj_set_style_text_font(lbl, font_zh_20(), 0);
                lv_obj_set_style_text_color(lbl, lv_color_hex(0xF5E3D8), 0);
                lv_obj_set_style_text_opa(lbl, LV_OPA_50, 0);
            } else if (dist == 2) {
                lv_obj_set_style_text_font(lbl, font_zh_20(), 0);
                lv_obj_set_style_text_color(lbl, lv_color_hex(0xE8CFC2), 0);
                lv_obj_set_style_text_opa(lbl, LV_OPA_30, 0);
            } else {
                lv_obj_set_style_text_font(lbl, font_zh_20(), 0);
                lv_obj_set_style_text_color(lbl, lv_color_hex(0xD8B8A8), 0);
                lv_obj_set_style_text_opa(lbl, LV_OPA_20, 0);
            }
        }
    }

    /* 3. 若用户刚手动滑动歌词（3 秒保护期内），仅刷新高亮而不强行抢回滚动条 */
    if (g_user_scroll_tick != 0 && lv_tick_elaps(g_user_scroll_tick) < 3000) {
        return;
    }
    g_user_scroll_tick = 0;

    /* 4. 刷新布局并平滑滚动，使当前高亮行精准停靠在视觉黄金位置（约 38% 高度处） */
    lv_obj_update_layout(g_lyr_scroll);
    lv_obj_t *target = (active_idx >= 0 && active_idx < g_lrc_doc.line_count)
                           ? g_line_lbls[active_idx]
                           : g_dots_lbl;
    if (!target) return;

    int32_t ty = lv_obj_get_y(target);
    int32_t th = lv_obj_get_height(target);
    int32_t scroll_y = ty - (int32_t)(LYR_PANEL_H * 0.38f) + (th / 2);
    if (scroll_y < 0) scroll_y = 0;
    lv_obj_scroll_to_y(g_lyr_scroll, scroll_y, animate ? LV_ANIM_ON : LV_ANIM_OFF);
}

/**
 * @brief  根据当前 g_lrc_doc 重建右侧可滚动歌词列表控件
 */
static void rebuild_lyrics_rows(void)
{
    if (!g_lyr_scroll) return;
    lv_obj_clean(g_lyr_scroll);
    memset(g_line_lbls, 0, sizeof(g_line_lbls));
    g_dots_lbl = NULL;
    g_active_line = -2;
    g_user_scroll_tick = 0;

    if (!g_has_lrc || g_lrc_doc.line_count <= 0) {
        lv_obj_t *empty_title = lv_label_create(g_lyr_scroll);
        lv_label_set_text(empty_title, "暂无同步歌词");
        lv_obj_set_width(empty_title, LV_PCT(100));
        lv_obj_set_style_text_font(empty_title, font_zh_28(), 0);
        lv_obj_set_style_text_color(empty_title, lv_color_hex(0xFFFFFF), 0);
        lv_obj_set_style_text_opa(empty_title, LV_OPA_70, 0);

        lv_obj_t *empty_hint = lv_label_create(g_lyr_scroll);
        lv_label_set_text(empty_hint, "将同名 .lrc 歌词文件放入 assets/music/ 目录\n即可自动通过 C 语言正则解析并同步滚动");
        lv_obj_set_width(empty_hint, LV_PCT(100));
        lv_label_set_long_mode(empty_hint, LV_LABEL_LONG_WRAP);
        lv_obj_set_style_text_font(empty_hint, font_zh_16(), 0);
        lv_obj_set_style_text_color(empty_hint, lv_color_hex(0xE8CFC2), 0);
        lv_obj_set_style_text_opa(empty_hint, LV_OPA_50, 0);
        lv_obj_scroll_to_y(g_lyr_scroll, 0, LV_ANIM_OFF);
        return;
    }

    /* 顶部前奏三点指示（还原参考图 "•••" 紧凑三圆点效果） */
    g_dots_lbl = lv_label_create(g_lyr_scroll);
    lv_label_set_text(g_dots_lbl, LV_SYMBOL_BULLET LV_SYMBOL_BULLET LV_SYMBOL_BULLET);
    lv_obj_set_width(g_dots_lbl, LV_PCT(100));
    lv_obj_set_style_text_font(g_dots_lbl, &lv_font_montserrat_28, 0);
    lv_obj_set_style_text_color(g_dots_lbl, lv_color_hex(0xFFFFFF), 0);
    lv_obj_set_style_text_letter_space(g_dots_lbl, 4, 0);

    for (int i = 0; i < g_lrc_doc.line_count; i++) {
        lv_obj_t *lbl = lv_label_create(g_lyr_scroll);
        lv_label_set_text(lbl, g_lrc_doc.lines[i].text);
        lv_obj_set_width(lbl, LV_PCT(100));
        lv_label_set_long_mode(lbl, LV_LABEL_LONG_WRAP);
        lv_obj_set_style_text_align(lbl, LV_TEXT_ALIGN_LEFT, 0);
        lv_obj_set_style_text_line_space(lbl, 6, 0);
        lv_obj_set_style_text_font(lbl, font_zh_20(), 0);
        lv_obj_set_style_text_color(lbl, lv_color_hex(0xE8CFC2), 0);
        lv_obj_set_style_text_opa(lbl, LV_OPA_40, 0);
        g_line_lbls[i] = lbl;
    }

    g_active_line = -1;
    apply_lyrics_focus(-1, false);
}

/* ==================== 交互事件回调与 120ms 高精度同步定时器 ==================== */

static void on_close_clicked(lv_event_t *e)
{
    (void)e;
    view_lyrics_hide();
}

static void on_play_pause_clicked(lv_event_t *e)
{
    (void)e;
    if (g_cbs.on_play_pause) g_cbs.on_play_pause();
}

static void on_prev_clicked(lv_event_t *e)
{
    (void)e;
    if (g_cbs.on_prev) g_cbs.on_prev();
}

static void on_next_clicked(lv_event_t *e)
{
    (void)e;
    if (g_cbs.on_next) g_cbs.on_next();
}

static void on_loop_clicked(lv_event_t *e)
{
    (void)e;
    if (g_cbs.on_toggle_loop) g_cbs.on_toggle_loop();
}

static void on_shuffle_clicked(lv_event_t *e)
{
    (void)e;
    if (g_cbs.on_toggle_shuffle) g_cbs.on_toggle_shuffle();
}

static void on_fav_clicked(lv_event_t *e)
{
    (void)e;
    g_favorited = !g_favorited;
    if (g_fav_lbl) {
        lv_label_set_text(g_fav_lbl, g_favorited ? "★" : "☆");
        lv_obj_set_style_text_color(g_fav_lbl,
                                    lv_color_hex(g_favorited ? 0xFDE047 : 0xFFFFFF), 0);
    }
    ui_show_toast(g_favorited ? "已收藏当前曲目" : "已取消收藏", false);
}

static void on_more_clicked(lv_event_t *e)
{
    (void)e;
    char tip[192];
    if (g_has_lrc) {
        const char *fname = strrchr(g_lrc_path, '/');
        snprintf(tip, sizeof(tip), "C正则已解析 %.64s · 共 %d 句歌词 (offset=%dms)",
                 fname ? (fname + 1) : g_lrc_path, g_lrc_doc.line_count, g_lrc_doc.offset_ms);
    } else {
        snprintf(tip, sizeof(tip), "当前曲目未匹配到 .lrc 歌词文件");
    }
    ui_show_toast(tip, false);
}

static void on_volume_changed(lv_event_t *e)
{
    lv_obj_t *sl = lv_event_get_target(e);
    int v = (int)lv_slider_get_value(sl);
    media_set_volume(v);
    if (g_vol_low_lbl) {
        lv_label_set_text(g_vol_low_lbl, v == 0 ? LV_SYMBOL_MUTE : LV_SYMBOL_VOLUME_MID);
    }
}

static void on_lyrics_user_touch(lv_event_t *e)
{
    (void)e;
    g_user_scroll_tick = lv_tick_get();
}

/**
 * @brief  120ms 周期歌词同步定时器，实时追踪播放毫秒进度并驱动歌词高亮与平滑滚动
 */
static void lyrics_sync_timer_cb(lv_timer_t *tmr)
{
    (void)tmr;
    media_state_t st = media_music_get_state();
    int elapsed_ms = (st == MEDIA_STATE_STOPPED) ? 0 : media_music_get_elapsed_ms();

    /* 更新进度条与剩余时间显示 */
    if (g_overlay && !lv_obj_is_hidden(g_overlay)) {
        int sec = elapsed_ms / 1000;
        int dur = (g_track_dur_sec > 0) ? g_track_dur_sec : 10;
        if (sec > dur) sec = dur;
        int rem = dur - sec;
        if (rem < 0) rem = 0;

        if (g_prog_slider) {
            lv_slider_set_value(g_prog_slider, elapsed_ms > dur * 1000 ? dur * 1000 : elapsed_ms, LV_ANIM_OFF);
        }
        char cb[16], rb[16];
        fmt_m_ss(sec, cb, sizeof(cb), false);
        fmt_m_ss(rem, rb, sizeof(rb), true);
        if (g_t_cur_lbl) lv_label_set_text(g_t_cur_lbl, cb);
        if (g_t_rem_lbl) lv_label_set_text(g_t_rem_lbl, rb);
    }

    if (!g_has_lrc || g_lrc_doc.line_count <= 0) return;

    int idx = (st == MEDIA_STATE_STOPPED) ? -1 : lrc_find_active_index(&g_lrc_doc, elapsed_ms);
    if (idx != g_active_line) {
        g_active_line = idx;
        if (g_overlay && !lv_obj_is_hidden(g_overlay)) {
            apply_lyrics_focus(idx, true);
        }
    }
}

/**
 * @brief  创建透明图标控制按钮（用于左侧播放控制排与顶部关闭键）
 */
static lv_obj_t *make_ghost_btn(lv_obj_t *parent, const char *sym, int w, int h,
                                const lv_font_t *font, lv_opa_t opa,
                                lv_event_cb_t cb, lv_obj_t **out_lbl)
{
    lv_obj_t *b = lv_button_create(parent);
    lv_obj_set_size(b, w, h);
    lv_obj_set_style_radius(b, LV_RADIUS_CIRCLE, 0);
    lv_obj_set_style_bg_color(b, lv_color_hex(0xFFFFFF), 0);
    lv_obj_set_style_bg_opa(b, LV_OPA_TRANSP, 0);
    lv_obj_set_style_bg_opa(b, LV_OPA_20, LV_STATE_PRESSED);
    lv_obj_set_style_border_width(b, 0, 0);
    lv_obj_set_style_shadow_width(b, 0, 0);
    lv_obj_set_style_pad_all(b, 0, 0);
    lv_obj_add_event_cb(b, cb, LV_EVENT_CLICKED, NULL);

    lv_obj_t *l = lv_label_create(b);
    lv_label_set_text(l, sym);
    lv_obj_set_style_text_font(l, font, 0);
    lv_obj_set_style_text_color(l, lv_color_hex(0xFFFFFF), 0);
    lv_obj_set_style_text_opa(l, opa, 0);
    lv_obj_center(l);
    if (out_lbl) *out_lbl = l;
    return b;
}

/**
 * @brief  创建半透明毛玻璃圆角小按钮（收藏与更多信息）
 */
static lv_obj_t *make_glass_pill_btn(lv_obj_t *parent, const char *txt, const lv_font_t *font,
                                     lv_event_cb_t cb, lv_obj_t **out_lbl)
{
    lv_obj_t *b = lv_button_create(parent);
    lv_obj_set_size(b, 30, 30);
    lv_obj_set_style_radius(b, LV_RADIUS_CIRCLE, 0);
    lv_obj_set_style_bg_color(b, lv_color_hex(0xFFFFFF), 0);
    lv_obj_set_style_bg_opa(b, LV_OPA_20, 0);
    lv_obj_set_style_bg_opa(b, LV_OPA_40, LV_STATE_PRESSED);
    lv_obj_set_style_border_width(b, 0, 0);
    lv_obj_set_style_shadow_width(b, 0, 0);
    lv_obj_set_style_pad_all(b, 0, 0);
    lv_obj_add_event_cb(b, cb, LV_EVENT_CLICKED, NULL);

    lv_obj_t *l = lv_label_create(b);
    lv_label_set_text(l, txt);
    lv_obj_set_style_text_font(l, font, 0);
    lv_obj_set_style_text_color(l, lv_color_hex(0xFFFFFF), 0);
    lv_obj_center(l);
    if (out_lbl) *out_lbl = l;
    return b;
}

/* ==================== 对外接口实现 ==================== */

void view_lyrics_init(const view_lyrics_callbacks_t *cbs)
{
    if (cbs) g_cbs = *cbs;
    if (g_inited) return;

    /* 1. 初始化专辑封面与模糊背景描述符 */
    render_procedural_artwork(0);

    g_cover_dsc.header.magic  = LV_IMAGE_HEADER_MAGIC;
    g_cover_dsc.header.cf     = LV_COLOR_FORMAT_ARGB8888;
    g_cover_dsc.header.flags  = 0;
    g_cover_dsc.header.w      = LYR_COVER_W;
    g_cover_dsc.header.h      = LYR_COVER_H;
    g_cover_dsc.header.stride = LYR_COVER_W * 4;
    g_cover_dsc.data_size     = sizeof(g_cover_buf);
    g_cover_dsc.data          = g_cover_buf;

    g_bg_dsc.header.magic  = LV_IMAGE_HEADER_MAGIC;
    g_bg_dsc.header.cf     = LV_COLOR_FORMAT_ARGB8888;
    g_bg_dsc.header.flags  = 0;
    g_bg_dsc.header.w      = LYR_BG_W;
    g_bg_dsc.header.h      = LYR_BG_H;
    g_bg_dsc.header.stride = LYR_BG_W * 4;
    g_bg_dsc.data_size     = sizeof(g_bg_buf);
    g_bg_dsc.data          = g_bg_buf;

    /* 2. 创建挂载于 lv_layer_top() 的 1024x600 全屏沉浸浮层 */
    g_overlay = lv_obj_create(lv_layer_top());
    lv_obj_set_size(g_overlay, 1024, 600);
    lv_obj_set_pos(g_overlay, 0, 0);
    lv_obj_set_style_bg_color(g_overlay, lv_color_hex(0x2B0E08), 0);
    lv_obj_set_style_bg_opa(g_overlay, LV_OPA_COVER, 0);
    lv_obj_set_style_border_width(g_overlay, 0, 0);
    lv_obj_set_style_radius(g_overlay, 0, 0);
    lv_obj_set_style_pad_all(g_overlay, 0, 0);
    lv_obj_set_scrollable(g_overlay, false);
    lv_obj_set_hidden(g_overlay, true);

    /* 2.1 全屏模糊光晕背景图（略微外扩覆盖 1024x600 边界，消除拉伸舍入黑边） */
    g_bg_img = lv_image_create(g_overlay);
    lv_image_set_src(g_bg_img, &g_bg_dsc);
    lv_obj_set_size(g_bg_img, 1040, 616);
    lv_obj_set_pos(g_bg_img, -8, -8);
    lv_image_set_inner_align(g_bg_img, LV_IMAGE_ALIGN_STRETCH);
    lv_obj_set_clickable(g_bg_img, false);

    /* 2.2 左上角关闭按钮 "✕" */
    lv_obj_t *btn_close = make_ghost_btn(g_overlay, LV_SYMBOL_CLOSE, 38, 38,
                                         &lv_font_montserrat_16, LV_OPA_70,
                                         on_close_clicked, NULL);
    lv_obj_set_pos(btn_close, 14, 12);

    /* 2.3 左侧面板：专辑封面 + 歌名信息 + 进度条 + 播控排 + 音量条 */
    lv_obj_t *left = lv_obj_create(g_overlay);
    lv_obj_set_size(left, 340, 520);
    lv_obj_set_pos(left, 82, 48);
    lv_obj_set_style_bg_opa(left, LV_OPA_TRANSP, 0);
    lv_obj_set_style_border_width(left, 0, 0);
    lv_obj_set_style_pad_all(left, 0, 0);
    lv_obj_set_flex_flow(left, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_flex_align(left, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    lv_obj_set_style_pad_row(left, 10, 0);
    lv_obj_set_scrollable(left, false);

    /* 方形圆角封面卡（带柔和阴影） */
    lv_obj_t *cover_box = lv_obj_create(left);
    lv_obj_set_size(cover_box, 290, 290);
    lv_obj_set_style_radius(cover_box, 14, 0);
    lv_obj_set_style_clip_corner(cover_box, true, 0);
    lv_obj_set_style_bg_color(cover_box, lv_color_hex(0x1E100C), 0);
    lv_obj_set_style_border_color(cover_box, lv_color_hex(0xFFFFFF), 0);
    lv_obj_set_style_border_opa(cover_box, LV_OPA_10, 0);
    lv_obj_set_style_border_width(cover_box, 1, 0);
    lv_obj_set_style_pad_all(cover_box, 0, 0);
    lv_obj_set_style_shadow_width(cover_box, 34, 0);
    lv_obj_set_style_shadow_ofs_y(cover_box, 12, 0);
    lv_obj_set_style_shadow_opa(cover_box, LV_OPA_50, 0);
    lv_obj_set_style_shadow_color(cover_box, lv_color_hex(0x000000), 0);
    lv_obj_set_scrollable(cover_box, false);

    g_cover_img = lv_image_create(cover_box);
    lv_image_set_src(g_cover_img, &g_cover_dsc);
    lv_obj_set_size(g_cover_img, 290, 290);
    lv_image_set_inner_align(g_cover_img, LV_IMAGE_ALIGN_STRETCH);
    lv_obj_center(g_cover_img);

    /* 歌名/歌手 + 收藏/更多按钮排 */
    lv_obj_t *meta_row = lv_obj_create(left);
    lv_obj_set_size(meta_row, 292, 46);
    lv_obj_set_style_bg_opa(meta_row, LV_OPA_TRANSP, 0);
    lv_obj_set_style_border_width(meta_row, 0, 0);
    lv_obj_set_style_pad_all(meta_row, 0, 0);
    lv_obj_set_style_margin_top(meta_row, 6, 0);
    lv_obj_set_flex_flow(meta_row, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(meta_row, LV_FLEX_ALIGN_SPACE_BETWEEN, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    lv_obj_set_scrollable(meta_row, false);

    lv_obj_t *meta_txt = lv_obj_create(meta_row);
    lv_obj_set_size(meta_txt, 218, LV_SIZE_CONTENT);
    lv_obj_set_style_bg_opa(meta_txt, LV_OPA_TRANSP, 0);
    lv_obj_set_style_border_width(meta_txt, 0, 0);
    lv_obj_set_style_pad_all(meta_txt, 0, 0);
    lv_obj_set_style_pad_row(meta_txt, 2, 0);
    lv_obj_set_flex_flow(meta_txt, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_scrollable(meta_txt, false);

    g_title_lbl = lv_label_create(meta_txt);
    lv_label_set_text(g_title_lbl, g_track_name);
    lv_obj_set_width(g_title_lbl, 216);
    lv_label_set_long_mode(g_title_lbl, LV_LABEL_LONG_SCROLL_CIRCULAR);
    lv_obj_set_style_text_font(g_title_lbl, font_zh_16(), 0);
    lv_obj_set_style_text_color(g_title_lbl, lv_color_hex(0xFFFFFF), 0);

    g_sub_lbl = lv_label_create(meta_txt);
    lv_label_set_text(g_sub_lbl, "本地音频 · C 正则歌词");
    lv_obj_set_width(g_sub_lbl, 216);
    lv_label_set_long_mode(g_sub_lbl, LV_LABEL_LONG_SCROLL_CIRCULAR);
    lv_obj_set_style_text_font(g_sub_lbl, font_zh_14(), 0);
    lv_obj_set_style_text_color(g_sub_lbl, lv_color_hex(0xF0D8CC), 0);
    lv_obj_set_style_text_opa(g_sub_lbl, LV_OPA_70, 0);

    lv_obj_t *meta_btns = lv_obj_create(meta_row);
    lv_obj_set_size(meta_btns, LV_SIZE_CONTENT, LV_SIZE_CONTENT);
    lv_obj_set_style_bg_opa(meta_btns, LV_OPA_TRANSP, 0);
    lv_obj_set_style_border_width(meta_btns, 0, 0);
    lv_obj_set_style_pad_all(meta_btns, 0, 0);
    lv_obj_set_style_pad_column(meta_btns, 8, 0);
    lv_obj_set_flex_flow(meta_btns, LV_FLEX_FLOW_ROW);
    lv_obj_set_scrollable(meta_btns, false);

    make_glass_pill_btn(meta_btns, "☆", font_zh_16(), on_fav_clicked, &g_fav_lbl);
    lv_obj_t *more_lbl = NULL;
    make_glass_pill_btn(meta_btns, "...", &lv_font_montserrat_16, on_more_clicked, &more_lbl);
    if (more_lbl) {
        lv_obj_set_style_text_letter_space(more_lbl, 1, 0);
        lv_obj_align(more_lbl, LV_ALIGN_CENTER, 0, -2);
    }

    /* 播放进度条 + 已播/剩余时间（左右预留 6px 边距防止圆形滑块在 0%/100% 处被裁切） */
    lv_obj_t *prog_box = lv_obj_create(left);
    lv_obj_set_size(prog_box, 304, 42);
    lv_obj_set_style_bg_opa(prog_box, LV_OPA_TRANSP, 0);
    lv_obj_set_style_border_width(prog_box, 0, 0);
    lv_obj_set_style_pad_hor(prog_box, 6, 0);
    lv_obj_set_style_pad_top(prog_box, 6, 0);
    lv_obj_set_style_pad_bottom(prog_box, 0, 0);
    lv_obj_set_style_pad_row(prog_box, 7, 0);
    lv_obj_set_flex_flow(prog_box, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_scrollable(prog_box, false);

    g_prog_slider = lv_slider_create(prog_box);
    lv_obj_set_size(g_prog_slider, 292, 5);
    lv_slider_set_range(g_prog_slider, 0, 10000);
    lv_obj_set_clickable(g_prog_slider, false);
    lv_obj_set_style_bg_color(g_prog_slider, lv_color_hex(0xFFFFFF), LV_PART_MAIN);
    lv_obj_set_style_bg_opa(g_prog_slider, LV_OPA_30, LV_PART_MAIN);
    lv_obj_set_style_bg_color(g_prog_slider, lv_color_hex(0xFFFFFF), LV_PART_INDICATOR);
    lv_obj_set_style_bg_opa(g_prog_slider, LV_OPA_90, LV_PART_INDICATOR);
    lv_obj_set_style_bg_color(g_prog_slider, lv_color_hex(0xFFFFFF), LV_PART_KNOB);
    lv_obj_set_style_pad_all(g_prog_slider, 3, LV_PART_KNOB);

    lv_obj_t *trow = lv_obj_create(prog_box);
    lv_obj_set_size(trow, 292, LV_SIZE_CONTENT);
    lv_obj_set_style_bg_opa(trow, LV_OPA_TRANSP, 0);
    lv_obj_set_style_border_width(trow, 0, 0);
    lv_obj_set_style_pad_all(trow, 0, 0);
    lv_obj_set_flex_flow(trow, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(trow, LV_FLEX_ALIGN_SPACE_BETWEEN, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);

    g_t_cur_lbl = lv_label_create(trow);
    lv_label_set_text(g_t_cur_lbl, "0:00");
    lv_obj_set_style_text_font(g_t_cur_lbl, font_zh_14(), 0);
    lv_obj_set_style_text_color(g_t_cur_lbl, lv_color_hex(0xFFFFFF), 0);
    lv_obj_set_style_text_opa(g_t_cur_lbl, LV_OPA_60, 0);

    g_t_rem_lbl = lv_label_create(trow);
    lv_label_set_text(g_t_rem_lbl, "-0:10");
    lv_obj_set_style_text_font(g_t_rem_lbl, font_zh_14(), 0);
    lv_obj_set_style_text_color(g_t_rem_lbl, lv_color_hex(0xFFFFFF), 0);
    lv_obj_set_style_text_opa(g_t_rem_lbl, LV_OPA_60, 0);

    /* 播放控制排：随机 / 上一首 / 播放暂停 / 下一首 / 循环 */
    lv_obj_t *ctrl_row = lv_obj_create(left);
    lv_obj_set_size(ctrl_row, 292, 46);
    lv_obj_set_style_bg_opa(ctrl_row, LV_OPA_TRANSP, 0);
    lv_obj_set_style_border_width(ctrl_row, 0, 0);
    lv_obj_set_style_pad_all(ctrl_row, 0, 0);
    lv_obj_set_flex_flow(ctrl_row, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(ctrl_row, LV_FLEX_ALIGN_SPACE_EVENLY, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    lv_obj_set_scrollable(ctrl_row, false);

    g_btn_shuffle = make_ghost_btn(ctrl_row, LV_SYMBOL_SHUFFLE, 36, 36,
                                   &lv_font_montserrat_16, LV_OPA_50, on_shuffle_clicked, &g_lbl_shuffle);
    make_ghost_btn(ctrl_row, LV_SYMBOL_PREV, 44, 44, &lv_font_montserrat_20, LV_OPA_90, on_prev_clicked, NULL);
    make_ghost_btn(ctrl_row, LV_SYMBOL_PLAY, 54, 54, &lv_font_montserrat_28, LV_OPA_COVER, on_play_pause_clicked, &g_lbl_play);
    make_ghost_btn(ctrl_row, LV_SYMBOL_NEXT, 44, 44, &lv_font_montserrat_20, LV_OPA_90, on_next_clicked, NULL);
    g_btn_loop = make_ghost_btn(ctrl_row, LV_SYMBOL_LOOP, 36, 36,
                                &lv_font_montserrat_16, LV_OPA_COVER, on_loop_clicked, &g_lbl_loop);

    /* 底部音量调节排 */
    lv_obj_t *vol_row = lv_obj_create(left);
    lv_obj_set_size(vol_row, 292, 26);
    lv_obj_set_style_bg_opa(vol_row, LV_OPA_TRANSP, 0);
    lv_obj_set_style_border_width(vol_row, 0, 0);
    lv_obj_set_style_pad_all(vol_row, 0, 0);
    lv_obj_set_style_pad_column(vol_row, 10, 0);
    lv_obj_set_flex_flow(vol_row, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(vol_row, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    lv_obj_set_scrollable(vol_row, false);

    g_vol_low_lbl = lv_label_create(vol_row);
    lv_label_set_text(g_vol_low_lbl, LV_SYMBOL_VOLUME_MID);
    lv_obj_set_style_text_font(g_vol_low_lbl, &lv_font_montserrat_14, 0);
    lv_obj_set_style_text_color(g_vol_low_lbl, lv_color_hex(0xFFFFFF), 0);
    lv_obj_set_style_text_opa(g_vol_low_lbl, LV_OPA_60, 0);

    g_vol_slider = lv_slider_create(vol_row);
    lv_obj_set_flex_grow(g_vol_slider, 1);
    lv_obj_set_height(g_vol_slider, 5);
    lv_slider_set_range(g_vol_slider, 0, 100);
    lv_slider_set_value(g_vol_slider, media_get_volume(), LV_ANIM_OFF);
    lv_obj_set_style_bg_color(g_vol_slider, lv_color_hex(0xFFFFFF), LV_PART_MAIN);
    lv_obj_set_style_bg_opa(g_vol_slider, LV_OPA_30, LV_PART_MAIN);
    lv_obj_set_style_bg_color(g_vol_slider, lv_color_hex(0xFFFFFF), LV_PART_INDICATOR);
    lv_obj_set_style_bg_opa(g_vol_slider, LV_OPA_90, LV_PART_INDICATOR);
    lv_obj_set_style_bg_color(g_vol_slider, lv_color_hex(0xFFFFFF), LV_PART_KNOB);
    lv_obj_set_style_pad_all(g_vol_slider, 4, LV_PART_KNOB);
    lv_obj_add_event_cb(g_vol_slider, on_volume_changed, LV_EVENT_VALUE_CHANGED, NULL);

    lv_obj_t *vol_hi = lv_label_create(vol_row);
    lv_label_set_text(vol_hi, LV_SYMBOL_VOLUME_MAX);
    lv_obj_set_style_text_font(vol_hi, &lv_font_montserrat_14, 0);
    lv_obj_set_style_text_color(vol_hi, lv_color_hex(0xFFFFFF), 0);
    lv_obj_set_style_text_opa(vol_hi, LV_OPA_60, 0);

    /* 2.4 右侧滚动歌词主舞台（隐藏滚动条，上下留白确保首尾句均可居中） */
    g_lyr_scroll = lv_obj_create(g_overlay);
    lv_obj_set_size(g_lyr_scroll, 512, LYR_PANEL_H);
    lv_obj_set_pos(g_lyr_scroll, 474, 28);
    lv_obj_set_style_bg_opa(g_lyr_scroll, LV_OPA_TRANSP, 0);
    lv_obj_set_style_border_width(g_lyr_scroll, 0, 0);
    lv_obj_set_style_pad_top(g_lyr_scroll, 196, 0);
    lv_obj_set_style_pad_bottom(g_lyr_scroll, 260, 0);
    lv_obj_set_style_pad_left(g_lyr_scroll, 12, 0);
    lv_obj_set_style_pad_right(g_lyr_scroll, 24, 0);
    lv_obj_set_style_pad_row(g_lyr_scroll, 24, 0);
    lv_obj_set_flex_flow(g_lyr_scroll, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_scrollbar_mode(g_lyr_scroll, LV_SCROLLBAR_MODE_OFF);
    lv_obj_set_scroll_dir(g_lyr_scroll, LV_DIR_VER);
    lv_obj_add_event_cb(g_lyr_scroll, on_lyrics_user_touch, LV_EVENT_PRESSING, NULL);

    /* 3. 启动 120ms 高精度同步定时器 */
    g_sync_timer = lv_timer_create(lyrics_sync_timer_cb, 120, NULL);
    g_inited = true;
}

void view_lyrics_load_track(const media_item_t *item, int track_idx)
{
    if (!g_inited) view_lyrics_init(NULL);
    if (!item) return;

    g_track_idx     = track_idx;
    g_track_dur_sec = item->duration_sec > 0 ? item->duration_sec : 10;
    snprintf(g_track_name, sizeof(g_track_name), "%s", item->name);
    snprintf(g_track_file, sizeof(g_track_file), "%s", item->filename);

    /* 1. 查找并使用 C 语言正则引擎解析配套 .lrc 歌词文件 */
    memset(&g_lrc_doc, 0, sizeof(g_lrc_doc));
    g_has_lrc = false;
    g_lrc_path[0] = '\0';

    if (lrc_find_for_audio(item->path, g_lrc_path, sizeof(g_lrc_path))) {
        if (lrc_parse_file(g_lrc_path, &g_lrc_doc) == 0 && g_lrc_doc.line_count > 0) {
            g_has_lrc = true;
            LOG_I("[Lyrics] C正则解析成功: %s (%d 句, title='%s', artist='%s')",
                  g_lrc_path, g_lrc_doc.line_count, g_lrc_doc.title, g_lrc_doc.artist);
        }
    }

    /* 2. 加载同名封面图或程序化生成对应氛围色板封面与模糊背景 */
    if (!try_load_track_cover_image(item->path)) {
        render_procedural_artwork(track_idx);
    }
    if (g_bg_img)    lv_obj_invalidate(g_bg_img);
    if (g_cover_img) lv_obj_invalidate(g_cover_img);

    /* 3. 刷新歌名与歌手/专辑元信息（优先展示正则解析出的 [ti]/[ar]/[al] 标签） */
    if (g_title_lbl) {
        const char *title = g_lrc_doc.title[0] ? g_lrc_doc.title : g_track_name;
        lv_label_set_text(g_title_lbl, title);
    }
    if (g_sub_lbl) {
        if (g_lrc_doc.artist[0] && g_lrc_doc.album[0]) {
            lv_label_set_text_fmt(g_sub_lbl, "%s — %s", g_lrc_doc.artist, g_lrc_doc.album);
        } else if (g_lrc_doc.artist[0]) {
            lv_label_set_text(g_sub_lbl, g_lrc_doc.artist);
        } else {
            lv_label_set_text_fmt(g_sub_lbl, "本地音频 — %s", g_track_file);
        }
    }

    if (g_prog_slider) {
        lv_slider_set_range(g_prog_slider, 0, g_track_dur_sec * 1000);
        lv_slider_set_value(g_prog_slider, 0, LV_ANIM_OFF);
    }
    char rb[16];
    fmt_m_ss(g_track_dur_sec, rb, sizeof(rb), true);
    if (g_t_cur_lbl) lv_label_set_text(g_t_cur_lbl, "0:00");
    if (g_t_rem_lbl) lv_label_set_text(g_t_rem_lbl, rb);

    /* 4. 重建右侧歌词视图 */
    rebuild_lyrics_rows();
}

void view_lyrics_show(void)
{
    if (!g_overlay) return;
    lv_obj_move_foreground(g_overlay);
    /* 采用纯不透明自底向上抽屉滑入，避免 1024x600 全屏图像软件 Alpha 混合导致的掉帧 */
    ui_anim_slide_show(g_overlay, 0, 140, 220);
    if (g_vol_slider) {
        lv_slider_set_value(g_vol_slider, media_get_volume(), LV_ANIM_OFF);
    }
    g_user_scroll_tick = 0;

    media_state_t st = media_music_get_state();
    int elapsed_ms = (st == MEDIA_STATE_STOPPED) ? 0 : media_music_get_elapsed_ms();
    int idx = (g_has_lrc && st != MEDIA_STATE_STOPPED)
                  ? lrc_find_active_index(&g_lrc_doc, elapsed_ms)
                  : -1;
    g_active_line = idx;
    apply_lyrics_focus(idx, false);
}

void view_lyrics_hide(void)
{
    if (g_overlay) {
        ui_anim_slide_hide(g_overlay, 0, 140, 180, NULL);
    }
}

void view_lyrics_hide_immediate(void)
{
    if (g_overlay) {
        ui_anim_cancel(g_overlay);
        lv_obj_set_hidden(g_overlay, true);
    }
}

bool view_lyrics_is_visible(void)
{
    return (g_overlay != NULL) && !lv_obj_is_hidden(g_overlay);
}

void view_lyrics_sync_controls(media_state_t state, bool loop, bool shuffle)
{
    if (g_lbl_play) {
        lv_label_set_text(g_lbl_play, state == MEDIA_STATE_PLAYING ? LV_SYMBOL_PAUSE : LV_SYMBOL_PLAY);
    }
    if (g_lbl_loop) {
        lv_obj_set_style_text_opa(g_lbl_loop, loop ? LV_OPA_COVER : LV_OPA_40, 0);
    }
    if (g_lbl_shuffle) {
        lv_obj_set_style_text_opa(g_lbl_shuffle, shuffle ? LV_OPA_COVER : LV_OPA_40, 0);
    }
    (void)g_btn_loop;
    (void)g_btn_shuffle;
}

const char *view_lyrics_get_current_line(void)
{
    if (!g_has_lrc || g_lrc_doc.line_count <= 0) return "";
    if (g_active_line >= 0 && g_active_line < g_lrc_doc.line_count) {
        return g_lrc_doc.lines[g_active_line].text;
    }
    return "";
}

bool view_lyrics_has_lrc(void)
{
    return g_has_lrc;
}
