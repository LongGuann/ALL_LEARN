/*
 * RK3568 framebuffer 练习：显示中国国旗。
 *
 * 在电脑上编译（-static 避免开发板 glibc 版本不匹配）：
 *   aarch64-linux-gnu-gcc -std=c11 -O2 -Wall -Wextra -static \
 *       08_中国国旗.c -o china_flag -lm
 * 在开发板上运行：
 *   cd /mnt/nfs/System_IO/Test
 *   ./china_flag
 *   按 Ctrl+C 退出。运行前请先停止 07 的循环刷色程序。
 * 可指定设备：./china_flag /dev/fb0
 * 电脑预览：用 gcc 编译后执行 ./china_flag --preview flag.ppm
 *
 * 旗面保持 3:2 比例，剩余屏幕填黑。五星使用 30×20 网格定位，
 * 四颗小星各有一个角尖朝向大星中心。
 * 几何依据：国旗制法说明（红、黄色采用适合屏幕显示的 RGB 值）。
 * https://www.gov.cn/xinwen/2020-12/24/5572913/files/ced32b3ff3644aa4bfe841b71050345f.pdf
 */

#include <fcntl.h>
#include <linux/fb.h>
#include <math.h>
#include <signal.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/ioctl.h>
#include <sys/mman.h>
#include <unistd.h>

#define PI 3.14159265358979323846
#define FLAG_RED 0x00de2910u
#define STAR_YELLOW 0x00ffde00u

static volatile sig_atomic_t stopped;

static void stop_display(int signo)
{
    (void)signo;
    stopped = 1;
}

/* 计算五角星的十个顶点，再用射线法判断像素是否在星形内部。 */
static void draw_star(uint32_t *image, unsigned width, unsigned height,
                      double cx, double cy, double radius, double angle)
{
    double vx[10], vy[10];
    const double inner = radius * sin(PI / 10.0) / sin(3.0 * PI / 10.0);
    for (int i = 0; i < 10; ++i) {
        double r = (i % 2 == 0) ? radius : inner;
        double a = angle + i * PI / 5.0;
        vx[i] = cx + r * cos(a);
        vy[i] = cy + r * sin(a);
    }

    int left = (int)fmax(0.0, floor(cx - radius));
    int top = (int)fmax(0.0, floor(cy - radius));
    int right = (int)fmin((double)width - 1.0, ceil(cx + radius));
    int bottom = (int)fmin((double)height - 1.0, ceil(cy + radius));
    for (int y = top; y <= bottom; ++y) {
        for (int x = left; x <= right; ++x) {
            double px = x + 0.5, py = y + 0.5;
            int inside = 0;
            for (int i = 0, j = 9; i < 10; j = i++) {
                if ((vy[i] > py) != (vy[j] > py) &&
                    px < (vx[j] - vx[i]) * (py - vy[i]) /
                         (vy[j] - vy[i]) + vx[i]) {
                    inside = !inside;
                }
            }
            if (inside) image[(size_t)y * width + (unsigned)x] = STAR_YELLOW;
        }
    }
}

/* 在独立的 32 位 RGB 缓冲区中作画，不把颜色值存进 char。 */
static uint32_t *make_flag(unsigned width, unsigned height)
{
    if (!width || !height || width > 16384 || height > 16384 ||
        (uint64_t)width * height > 64000000) {
        fprintf(stderr, "Unsupported screen size: %u x %u\n", width, height);
        return NULL;
    }
    uint32_t *image = calloc((size_t)width * height, sizeof(*image));
    if (!image) {
        perror("allocate image");
        return NULL;
    }

    double unit = fmin(width / 30.0, height / 20.0);
    double ox = (width - 30.0 * unit) / 2.0;
    double oy = (height - 20.0 * unit) / 2.0;
    for (unsigned y = 0; y < height; ++y) {
        for (unsigned x = 0; x < width; ++x) {
            if (x + 0.5 >= ox && x + 0.5 < ox + 30.0 * unit &&
                y + 0.5 >= oy && y + 0.5 < oy + 20.0 * unit) {
                image[(size_t)y * width + x] = FLAG_RED;
            }
        }
    }

    draw_star(image, width, height, ox + 5.0 * unit, oy + 5.0 * unit,
              3.0 * unit, -PI / 2.0);
    const double small[4][2] = {{10, 2}, {12, 4}, {12, 7}, {10, 9}};
    for (int i = 0; i < 4; ++i) {
        double x = small[i][0], y = small[i][1];
        draw_star(image, width, height, ox + x * unit, oy + y * unit,
                  unit, atan2(5.0 - y, 5.0 - x));
    }
    return image;
}

static int save_preview(const char *path)
{
    const unsigned width = 1024, height = 600;
    uint32_t *image = make_flag(width, height);
    if (!image) return 1;
    FILE *out = fopen(path, "wb");
    if (!out) {
        perror(path);
        free(image);
        return 1;
    }
    int failed = fprintf(out, "P6\n%u %u\n255\n", width, height) < 0;
    for (size_t i = 0; i < (size_t)width * height && !failed; ++i) {
        unsigned char rgb[3] = {
            (unsigned char)(image[i] >> 16),
            (unsigned char)(image[i] >> 8),
            (unsigned char)image[i]
        };
        if (fwrite(rgb, 1, sizeof(rgb), out) != sizeof(rgb)) failed = 1;
    }
    if (fclose(out) != 0) failed = 1;
    free(image);
    if (failed) fprintf(stderr, "Failed to save preview: %s\n", path);
    return failed;
}

static int field_valid(struct fb_bitfield field, unsigned bpp, int optional)
{
    if (!field.length) return optional;
    return field.length <= 8 && field.offset < bpp &&
           field.length <= bpp - field.offset && !field.msb_right;
}

static uint32_t pack_channel(unsigned value, struct fb_bitfield field)
{
    if (!field.length) return 0;
    return ((value * ((1u << field.length) - 1u) + 127u) / 255u)
           << field.offset;
}

int main(int argc, char **argv)
{
    if (argc == 3 && strcmp(argv[1], "--preview") == 0)
        return save_preview(argv[2]);
    if (argc > 2 || (argc == 2 && argv[1][0] == '-')) {
        fprintf(stderr, "Usage: %s [/dev/fb0]\n"
                        "       %s --preview flag.ppm\n", argv[0], argv[0]);
        return argc == 2 && strcmp(argv[1], "--help") == 0 ? 0 : 1;
    }

    const char *device = argc == 2 ? argv[1] : "/dev/fb0";
    int fd = open(device, O_RDWR);
    if (fd < 0) {
        perror(device);
        return 1;
    }
    struct fb_var_screeninfo var;
    struct fb_fix_screeninfo fix;
    if (ioctl(fd, FBIOGET_VSCREENINFO, &var) == -1 ||
        ioctl(fd, FBIOGET_FSCREENINFO, &fix) == -1) {
        perror("get framebuffer info");
        close(fd);
        return 1;
    }

    unsigned bpp = var.bits_per_pixel;
    if ((bpp != 16 && bpp != 24 && bpp != 32) ||
        fix.type != FB_TYPE_PACKED_PIXELS || fix.visual != FB_VISUAL_TRUECOLOR ||
        var.grayscale || var.nonstd ||
        !field_valid(var.red, bpp, 0) || !field_valid(var.green, bpp, 0) ||
        !field_valid(var.blue, bpp, 0) || !field_valid(var.transp, bpp, 1)) {
        fprintf(stderr, "Unsupported framebuffer format: bpp=%u, type=%u, visual=%u\n",
                bpp, fix.type, fix.visual);
        close(fd);
        return 1;
    }
    uint32_t rm = pack_channel(255, var.red), gm = pack_channel(255, var.green);
    uint32_t bm = pack_channel(255, var.blue), am = pack_channel(255, var.transp);
    unsigned bytes = bpp / 8;
    uint64_t right = ((uint64_t)var.xoffset + var.xres) * bytes;
    uint64_t bottom = (uint64_t)var.yoffset + var.yres;
    if ((rm & gm) || (rm & bm) || (gm & bm) || ((rm | gm | bm) & am) ||
        !var.xres || !var.yres || right > fix.line_length ||
        (uint64_t)var.xoffset + var.xres > var.xres_virtual ||
        bottom > var.yres_virtual ||
        (bottom - 1) * fix.line_length + right > fix.smem_len) {
        fprintf(stderr, "Invalid framebuffer layout or insufficient framebuffer memory.\n");
        close(fd);
        return 1;
    }

    uint32_t *image = make_flag(var.xres, var.yres);
    if (!image) {
        close(fd);
        return 1;
    }
    unsigned char *fb = mmap(NULL, fix.smem_len, PROT_READ | PROT_WRITE,
                             MAP_SHARED, fd, 0);
    if (fb == MAP_FAILED) {
        perror("mmap framebuffer");
        free(image);
        close(fd);
        return 1;
    }

    signal(SIGINT, stop_display);
    signal(SIGTERM, stop_display);
    printf("Framebuffer %s: %u x %u, %u bpp, stride=%u, offset=(%u,%u)\n"
           "Showing the Chinese flag. Press Ctrl+C to exit.\n",
           device, var.xres, var.yres, bpp, fix.line_length, var.xoffset, var.yoffset);
    fflush(stdout);

    /* RK3568 为小端：按驱动报告的 RGB 位域打包，按真实行跨度和偏移写入。 */
    for (unsigned y = 0; y < var.yres; ++y) {
        unsigned char *row = fb + ((size_t)y + var.yoffset) * fix.line_length +
                             (size_t)var.xoffset * bytes;
        for (unsigned x = 0; x < var.xres; ++x) {
            uint32_t rgb = image[(size_t)y * var.xres + x];
            uint32_t pixel = pack_channel((rgb >> 16) & 255, var.red) |
                             pack_channel((rgb >> 8) & 255, var.green) |
                             pack_channel(rgb & 255, var.blue) | am;
            for (unsigned byte = 0; byte < bytes; ++byte)
                row[(size_t)x * bytes + byte] = (unsigned char)(pixel >> (8 * byte));
        }
    }
    free(image);
    while (!stopped) sleep(1);
    munmap(fb, fix.smem_len);
    close(fd);
    return 0;
}
