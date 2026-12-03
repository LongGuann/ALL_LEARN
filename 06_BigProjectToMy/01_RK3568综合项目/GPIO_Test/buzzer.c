#include <stdio.h>
#include <sys/types.h>
#include <sys/stat.h>
#include <fcntl.h>
#include <unistd.h>
#include <string.h>

void buzzer_init(void)
{
    int fd;
    char buf[4];

    // 打开 GPIO
    fd = open("/sys/class/gpio/export", O_WRONLY);
    if (fd >= 0)
    {
        write(fd, "111", 3);
        close(fd);
    }

    // 设置为输出模式
    sprintf(buf, "out");

    fd = open("/sys/class/gpio/gpio111/direction", O_WRONLY);
    if (fd >= 0)
    {
        write(fd, buf, 3);
        close(fd);
    }
}

int main(int argc, char const *argv[])
{
    buzzer_init(); // 必须打开！！！

    int fd = open("/sys/class/gpio/gpio111/value", O_WRONLY);
    if (fd < 0)
    {
        perror("open error");
        return -1;
    }

    while (1)
    {
        write(fd, "1", 1); // 响
        usleep(100000);    // 保持 100ms
        write(fd, "0", 1); // 不响
        usleep(100000);    // 保持 100ms
        write(fd, "1", 1); // 响
        usleep(100000);    // 保持 100ms
        write(fd, "0", 1); // 不响
        usleep(100000);    // 保持 100ms

        sleep(5);
    }

    close(fd);
    return 0;
}