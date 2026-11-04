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

#define height 600
#define width 1024

int open_img(const char * img);
void write_img(unsigned char *buf_bmp, int *lcd_p);
void my_fun(int *x, int *y, int fd);

int main() {

    // 打开显示屏
    int fd_lcd = open("/dev/fb0", O_RDWR);
    if(fd_lcd == -1) {
        perror("fd_lcd open failed");
        return -1;
    }

    // 申请内存映射
    int *lcd_p = mmap(NULL, 1024 * 600 * 4, PROT_READ | PROT_WRITE,
                        MAP_SHARED, fd_lcd, 0);
    if(lcd_p == MAP_FAILED) {
        perror("mmap is failed\n");
        return -1;
    }

    // 打开图片
    int fd_bmp1 = open_img("./bmp/image1.bmp");
    if(fd_bmp1 == -1) return -1;

    int fd_bmp2 = open_img("./bmp/image2.bmp");
    if(fd_bmp2 == -1) return -1;

    // 偏移bmp文件头
    lseek(fd_bmp1, 138, SEEK_SET);

    // 创建位图缓冲区
    unsigned char buf_bmp[height * width * 3] = {0};

    // 读取像素信息
    read(fd_bmp1, buf_bmp, sizeof(buf_bmp));

    // 处理图像数据
    write_img(buf_bmp, lcd_p);

    // 解除内存映射
    munmap(lcd_p, height * width * 4);
    
    // 关闭文件
    close(fd_lcd);
    close(fd_bmp1);

    return 0;
}

// 打开图片文件
int open_img(const char * img) {
    int fd_bmp = open(img, O_RDONLY);
    if(fd_bmp == -1) {
        perror(img);
        return -1;
    }
    return fd_bmp;
}

// 写入图片到屏幕
void write_img(unsigned char *buf_bmp, int *lcd_p) {
    int x = 0, y = 0;
    for(y = 0; y < 600; y++) {
        for(x = 0; x < 1024; x++) {
            lcd_p[1024 * (599 - y) + x] = buf_bmp[3 * (1024 * y + x) + 2] << 16 |
                                          buf_bmp[3 * (1024 * y + x) + 1] << 8  |
                                          buf_bmp[3 * (1024 * y + x)];
        }
    }
}

// 触摸屏幕
void my_fun(int *x, int *y, int fd) {
    struct input_event info;
    while(1) {
        read(fd, &info, sizeof(struct input_event));
        
        // 判断事件类型 type
        if(info.type == EV_ABS && info.code == ABS_X)  *x = info.value;  // 检测到的x轴坐标
        if(info.type == EV_ABS && info.code == ABS_Y)  *y = info.value;  // 检测到的y轴坐标
        if(info.type == EV_KEY && info.code == BTN_TOUCH && info.value == 0)  { // 打印触摸点坐标 1024 * 600
            printf("X轴坐标为:%d ", *x);
            printf("Y轴坐标为:%d \n", *y);
        }
        break;
    }
}
