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


#define RED 0x00ff0000
#define YELL 0x00ffee00
#define YY 0x00664400

void Flag_Fn();
void flag_water();
void water_flag();
void show_cry();
void mmap_color_water();

int main() {

    mmap_color_water();

    return 0;
}

// 国旗反转显示
void Flag_Fn() {
        // 打开文件
    int fd = open("/dev/fb0", O_RDWR);
    if(fd == -1) {
        perror("open fb0 fail");
        return;
    }

    // 写入颜色

    int high = 1024;
    int weight = 600;
    int buf[1024 * 600] = {0};

    for(int i = 0; i < high * weight; i++) {
        if(i < high * weight / 3)
        buf[i] = YELL;
        else if(i > high * weight / 3 && i < high * weight / 3 * 2)
        buf[i] = RED;
        else if(i > high * weight / 3 * 2 )
        buf[i] = YY;
    }
    write(fd, buf, sizeof(buf));

    // 关闭文件
    close(fd);
}

// 流动颜色国旗
void flag_water() {
    int fd = open("/dev/fb0", O_RDWR);
    if(fd == -1) {
        perror("文件打开失败");
        return;
    }

    int high = 1024;
    int weight = 600;
    int buf[1024 * 600] = {0};

    while(1) {
        for(int i = 0; i < high * weight; i++) {
            if(i < high * weight / 3)
            buf[i] = YELL;
        else if(i > high * weight / 3 && i < high * weight / 3 * 2)
            buf[i] = RED;
        else if(i > high * weight / 3 * 2 )
            buf[i] = YY;
        }
        lseek(fd, 0, SEEK_SET);
        write(fd, buf, sizeof(buf));
        sleep(1);
        
        for(int i = 0; i < high * weight; i++) {
            if(i < high * weight / 3)
            buf[i] = RED;
        else if(i > high * weight / 3 && i < high * weight / 3 * 2)
            buf[i] = YY;
        else if(i > high * weight / 3 * 2 )
            buf[i] = YELL;
        }
        lseek(fd, 0, SEEK_SET);
        write(fd, buf, sizeof(buf));
        sleep(1);
        for(int i = 0; i < high * weight; i++) {
            if(i < high * weight / 3)
            buf[i] = YY;
        else if(i > high * weight / 3 && i < high * weight / 3 * 2)
            buf[i] = YELL;
        else if(i > high * weight / 3 * 2 )
            buf[i] = RED;
        }
        lseek(fd, 0, SEEK_SET);
        write(fd, buf, sizeof(buf));
        sleep(1);
    }
}

void water_flag() {

    int fd = open("/dev/fb0", O_RDWR);
    if(fd == -1) {
        perror("文件打开失败");
        return;
    }

    int width = 1024;
    int height = 600;
    int offset = 0;
    int buf[1024 * 600] = {0};

    while (1) {
        for (int i = 0; i < width * height; i++) {  
            int source_y = (i / width + offset) % height;// 移动后，该显示原图的哪一行  i / width ->当前像素在哪一行

            if (source_y < height / 3)
                buf[i] = YELL;
            else if (source_y < height * 2 / 3)
                buf[i] = RED;
            else
                buf[i] = YY;
        }

        lseek(fd, 0, SEEK_SET);
        write(fd, buf, sizeof(buf));  // 每画完一帧，就显示一次

        /*
            offset + 2：每帧向上移动 2 行，数值越大移动越快。
            % height：颜色移出上边界后，从底部重新进入。
            usleep(30000)：约每秒 33 帧，运动会比 sleep(1) 连贯
        */

        offset = (offset + 2) % height;
        usleep(30000);                // 每帧约 30 毫秒
    }
}

// 显示实心圆
void show_cry() {
    
    int fd = open("/dev/fb0", O_RDWR);
    if(fd == -1) {
        perror("文件打开失败");
        return;
    }

    int buf[1024 * 600] = {0};
    int width = 1024;
    int height = 600;

    int cx = width / 2;   // 圆心横坐标
    int cy = height / 2;  // 圆心纵坐标
    int r = 100;         // 半径，单位：像素

    for (int y = 0; y < height; y++) {
        for (int x = 0; x < width; x++) {
            int dx = x - cx;
            int dy = y - cy;

            if (dx * dx + dy * dy <= r * r)
                buf[y * width + x] = RED;
            else
                buf[y * width + x] = 0x000000; // 黑色背景
        }
    }

    lseek(fd, 0, SEEK_SET);
    write(fd, buf, sizeof(buf));
}

void mmap_color_water() {
        int fd = open("/dev/fb0", O_RDWR);
    if(fd == -1) {
        perror("文件打开失败");
        return;
    }

    int buf[1024 * 600] = {0};
    int width = 1024;
    int height = 600;

    int *lcd_fd = mmap(NULL, height * width * 4, PROT_READ | PROT_WRITE,
                        MAP_SHARED, fd, 0);

    if(lcd_fd == MAP_FAILED) {
        perror("mmap lcd error\n");
        return;
    }


    while(1) {
        for(int i = 0; i < height * width; i++) {
            lcd_fd[i] = RED;
        }
        sleep(1);
        for(int i = 0; i < height * width; i++) {
            lcd_fd[i] = YY;
        }
        sleep(1);
        for(int i = 0; i < height * width; i++) {
            lcd_fd[i] = YELL;
        }
        sleep(1);

    }
}
