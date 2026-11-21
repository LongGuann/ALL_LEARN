/*
 * 思路二：用图片路径数组和下标，根据触点左右选择上一张或下一张。
 * 左半屏：1 -> 3 -> 2 -> 1；右半屏：1 -> 2 -> 3 -> 1。
 *
 * 固定参数：1024x600、32 位显示屏；24 位 BMP，像素从第 138 字节开始，
 * BMP 像素按从下到上的顺序保存。触摸 X 坐标为 0~1023。
 * 在包含 bmp 目录的目录下运行，三张图片分别为：
 * ./bmp/image1.bmp、./bmp/image2.bmp、./bmp/image3.bmp。
 */

#include <fcntl.h>
#include <unistd.h>
#include <sys/mman.h>
#include <linux/input.h>

#define width  1024
#define height 600

// 读取一张 BMP，并显示到屏幕
void show_img(const char *name, int *lcd_p)
{
    static unsigned char buf[width * height * 3];

    int fd = open(name, O_RDONLY);
    lseek(fd, 138, SEEK_SET);
    read(fd, buf, sizeof(buf));
    close(fd);

    for (int y = 0; y < height; y++) {
        for (int x = 0; x < width; x++) {
            int n = 3 * (y * width + x);

            lcd_p[(height - 1 - y) * width + x] =
                buf[n + 2] << 16 |
                buf[n + 1] << 8  |
                buf[n];
        }
    }
}

int main(void)
{
    const char *img[] = {
        "./bmp/image1.bmp",
        "./bmp/image2.bmp",
        "./bmp/image3.bmp"
    };

    int fd_lcd = open("/dev/fb0", O_RDWR);
    int fd_touch = open("/dev/input/event6", O_RDONLY);

    int *lcd_p = mmap(NULL, width * height * 4,
                     PROT_READ | PROT_WRITE,
                     MAP_SHARED, fd_lcd, 0);

    int i = 0;
    int x = 0;
    struct input_event info;

    // 启动时显示第一张图片
    show_img(img[i], lcd_p);

    while (1) {
        read(fd_touch, &info, sizeof(info));

        // 保存最近一次收到的触点横坐标
        if (info.type == EV_ABS && info.code == ABS_X) {
            x = info.value;
        }

        // 手指松开时，根据横坐标切换一次
        if (info.type == EV_KEY &&
            info.code == BTN_TOUCH &&
            info.value == 0) {

            if (x < width / 2) {
                i = (i + 2) % 3;    // 左半屏：上一张
            } else {
                i = (i + 1) % 3;    // 右半屏：下一张
            }

            show_img(img[i], lcd_p);
        }
    }
}
