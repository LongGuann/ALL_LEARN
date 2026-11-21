#include <stdio.h>
#include <fcntl.h>
#include <unistd.h>
#include <stdint.h>
#include <linux/fb.h>
#include <sys/ioctl.h>
#include <string.h>
#include <sys/types.h>
#include <sys/stat.h>
#include <sys/mman.h>
#include </usr/include/linux/input.h>
#include </usr/include/linux/input-event-codes.h>

int main() {

    // 打开文件 显示屏 - 图片
    int fd_lcd = open("/dev/fb0", O_RDWR);
    if(fd_lcd == -1) {
        perror("open fd_lcd is failed");
        return -1;
    }

    int fd_bmp = open("image.bmp", O_RDONLY);
    if(fd_bmp == -1) {
        perror("open fd_bmp is failed");
        return -1;
    }
    
    // 申请内存映射
    int *lcd_p = mmap(NULL, 1024 * 600 * 4, PROT_READ | PROT_WRITE,
                        MAP_SHARED, fd_lcd, 0);
    if(lcd_p == MAP_FAILED) {
        perror("mmap is failed");
        return -1;
    }

    // 光标偏移过bmp图片前缀字节量
    lseek(fd_bmp, 138, SEEK_SET);

    // 读取像素信息
    unsigned char buf_bmp[1024 * 600 * 3] = {0};
    read(fd_bmp, buf_bmp, sizeof(buf_bmp));

    // 写入像素信息到屏幕内存
    int x = 0, y = 0;
    for(y = 0; y < 600; y++) {
        for(x = 0; x < 1024; x++) {
            lcd_p[1024 * (599 - y) + x] = buf_bmp[3 * (1024 * y + x) + 2] << 16 |
                                          buf_bmp[3 * (1024 * y + x) + 1] << 8  |
                                          buf_bmp[3 * (1024 * y + x)];
        }
    }

    // 关闭文件和映射
    munmap(lcd_p, 1024 * 600 * 4);
    close(fd_lcd);
    close(fd_bmp);

    return 0;
}