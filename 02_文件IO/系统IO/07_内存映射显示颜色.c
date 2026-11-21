#include <stdio.h>
#include <fcntl.h>
#include <unistd.h>
#include <stdint.h>
#include <error.h>
#include <linux/fb.h>
#include <sys/ioctl.h>
#include <string.h>
#include <sys/types.h>
#include <sys/stat.h>
#include <sys/mman.h>

#define RED 0x00ff0000
#define YELL 0x00ffee00
#define YY 0x00664400

int main () {


    int fd = open("/dev/fb0", O_RDWR);
    if(fd == -1) {
        perror("the fb0 is failed\n");
        return 1;
    }
        
    int width = 1024;
    int height = 600;
    int buf[1024 * 600] = {0};

    int *lcd_fd = mmap(NULL, height * width * 4, PROT_READ | PROT_WRITE,
                        MAP_SHARED, fd, 0);

    if(lcd_fd == MAP_FAILED) {
        perror("mmap lcd error\n");
        return 1;
    }

    for(int i = 0; i < height * width; i++) {
        lcd_fd[i] = RED;
    }

    munmap(lcd_fd, height * width * 4);

    close(fd);
    return 0;
}