#include <errno.h>
#include <fcntl.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#define GPIO_SYSFS "/sys/class/gpio"
#define LED_GPIO "120"
#define LED_PATH GPIO_SYSFS "/gpio" LED_GPIO

static int write_gpio(const char *path, const char *value)
{
    int fd = open(path, O_WRONLY);
    if (fd < 0) {
        perror(path);
        return -1;
    }

    size_t length = strlen(value);
    ssize_t written;
    do {
        written = write(fd, value, length);
    } while (written < 0 && errno == EINTR);

    if (written != (ssize_t)length) {
        if (written >= 0) {
            errno = EIO;
        }
        perror(path);
        close(fd);
        return -1;
    }

    if (close(fd) < 0) {
        perror(path);
        return -1;
    }
    return 0;
}

int main(void)
{
    if (access(LED_PATH, F_OK) < 0 &&
        write_gpio(GPIO_SYSFS "/export", LED_GPIO) < 0) {
        return EXIT_FAILURE;
    }

    if (write_gpio(LED_PATH "/direction", "out") < 0) {
        return EXIT_FAILURE;
    }

    for (;;) {
        if (write_gpio(LED_PATH "/value", "1") < 0) {
            return EXIT_FAILURE;
        }
        sleep(1);
        if (write_gpio(LED_PATH "/value", "0") < 0) {
            return EXIT_FAILURE;
        }
        sleep(1);
    }
}
