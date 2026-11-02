#include <stdio.h>
#include <sys/types.h>
#include <sys/stat.h>
#include <fcntl.h>
#include <error.h>

int main() {
    int fd = open("Test.txt", O_RDONLY);
    if(fd == 1) {
        printf("打开成功\n");
        return 0;
    } else {
        printf("打开失败\n");
    }

    return -1;
}