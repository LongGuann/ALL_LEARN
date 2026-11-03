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

    while(1) {
        for(int i = 0; i < high * weight; i++) {
            buf[i] = YY;
        }
        write(fd, buf, sizeof(buf));
        sleep(1);
        lseek(fd, 0, SEEK_SET);
        for(int i = 0; i < high * weight; i++) {
            buf[i] = RED;
        }
        write(fd, buf, sizeof(buf));
        sleep(1);
        lseek(fd, 0, SEEK_SET);
        for(int i = 0; i < high * weight; i++) {
            buf[i] = YELL;
        }
        write(fd, buf, sizeof(buf));
        lseek(fd, 0, SEEK_SET);
        sleep(1);
    }
    // write(fd, buf, sizeof(buf));

    // 关闭文件
    close(fd);

    return 0;
}