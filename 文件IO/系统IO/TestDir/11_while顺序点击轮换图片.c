/*
 * 思路三：参考 07_循环颜色.c，在 while 中依次写三段显示操作。
 * 把原来的 sleep(1) 换成 wait_touch()，每点击一次再执行下一段。
 * 图片顺序：1 -> 2 -> 3 -> 1；点击位置不限。
 *
 * 固定参数：1024x600、32 位显示屏；24 位 BMP，像素从第 138 字节开始，
 * BMP 像素按从下到上的顺序保存。设备路径沿用原程序。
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

// 等待一次点击，手指松开后才返回
void wait_touch(int fd)
{
    struct input_event info;

    while (1) {
        read(fd, &info, sizeof(info));

        if (info.type == EV_KEY &&
            info.code == BTN_TOUCH &&
            info.value == 0) {
            return;
        }
    }
}

int main(void)
{
    int fd_lcd = open("/dev/fb0", O_RDWR);
    int fd_touch = open("/dev/input/event6", O_RDONLY);

    int *lcd_p = mmap(NULL, width * height * 4,
                     PROT_READ | PROT_WRITE,
                     MAP_SHARED, fd_lcd, 0);

    while (1) {
        show_img("./bmp/image1.bmp", lcd_p);
        wait_touch(fd_touch);

        show_img("./bmp/image2.bmp", lcd_p);
        wait_touch(fd_touch);

        show_img("./bmp/image3.bmp", lcd_p);
        wait_touch(fd_touch);
    }
}
