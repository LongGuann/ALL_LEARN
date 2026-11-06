#include "myhead.h"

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
    FILE *fd_log = fopen("touch_log.txt", "a");
    if (fd_log == NULL) {
        perror("打开日志文件失败");
        return -1;
    }

    int *lcd_p = mmap(NULL, width * height * 4,
                     PROT_READ | PROT_WRITE,
                     MAP_SHARED, fd_lcd, 0);

    time_t now_time;

    while (1) {
        show_img("./bmp/image1.bmp", lcd_p);
        now_time = time(NULL);
        if (fprintf(fd_log, "curTime: %s", ctime(&now_time)) < 0 ||
            fflush(fd_log) == EOF) {
            perror("写入日志文件失败");
            return -1;
        }
        wait_touch(fd_touch);

        show_img("./bmp/image2.bmp", lcd_p);
        now_time = time(NULL);
        if (fprintf(fd_log, "curTime: %s", ctime(&now_time)) < 0 ||
            fflush(fd_log) == EOF) {
            perror("写入日志文件失败");
            return -1;
        }
        wait_touch(fd_touch);

        show_img("./bmp/image3.bmp", lcd_p);
        now_time = time(NULL);
        if (fprintf(fd_log, "curTime: %s", ctime(&now_time)) < 0 ||
            fflush(fd_log) == EOF) {
            perror("写入日志文件失败");
            return -1;
        }
        wait_touch(fd_touch);
    }
}
