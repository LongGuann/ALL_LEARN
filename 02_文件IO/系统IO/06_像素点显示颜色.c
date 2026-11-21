#include <stdio.h>
#include <fcntl.h>
#include <unistd.h>
#include <stdint.h>
#include <linux/fb.h>
#include <sys/ioctl.h>
#include <string.h>
#include <sys/types.h>
#include <sys/stat.h>


#define RED 0x00ff0000
#define YELL 0x00ffee00
#define YY 0x00664400
int main() {

    // 打开文件
    int fd = open("/dev/fb0", O_RDWR);
    if(fd == -1) {
        perror("open fb0 fail");
        return 1;
    }

    // 写入颜色

    int high = 1024;
    int weight = 600;
    int buf[1024 * 600] = {0};
    // for(int i = 0; i < high * weight / 3; i++) {
    //     buf[i] = YY;
    // }
    // for(int i = high * weight / 3; i < high * weight / 3 * 2; i++) {
    //     buf[i] = RED;
    // }
    // for(int i = high * weight / 3 * 2; i < high * weight; i++) {
    //     buf[i] = YELL;
    // }

    for(int i = 0; i < high * weight; i++) {
        if(i < high * weight / 3)
        buf[i] = YY;
        else if(i > high * weight / 3 && i < high * weight / 3 * 2)
        buf[i] = RED;
        else if(i > high * weight / 3 * 2 )
        buf[i] = YELL;
    }
    write(fd, buf, sizeof(buf));

    // 关闭文件
    close(fd);

    return 0;
}