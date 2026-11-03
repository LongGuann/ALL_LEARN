#include <stdio.h>
#include <fcntl.h>
#include <unistd.h>
#include <linux/fb.h>
#include <sys/ioctl.h>
#include <string.h>
#include <sys/types.h>
#include <sys/stat.h>

int main() {

    int fd = open("/dev/fb0", O_RDWR);
    if(fd == -1) {
        return -1;
    }

    struct fb_var_screeninfo fb_lcd;
    ioctl(fd, FBIOGET_VSCREENINFO, &fb_lcd);

    close(fd);

    printf("%u\n", fb_lcd.xres);


    return 0;
}