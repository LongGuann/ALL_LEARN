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

void my_fun(int *x, int *y, int fd);

int main() {

    int fd = open("/dev/input/event6", O_RDONLY);
    if(fd == -1) {
        perror("event6 failed");
        return -1;
    }
    

    int x = -1, y = -1;

    while(1) {
        my_fun(&x, &y, fd);
        if(x < 512 && x >= 0)           puts("点击左侧");
        else if(x >= 512 && x < 1024)   puts("点击右边");
        else                            puts("错误触摸");

    }

    close(fd);

    return 0;
}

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