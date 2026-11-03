#include <stdio.h>
#include <sys/types.h>
#include <sys/stat.h>
#include <fcntl.h>
#include <error.h>
#include <unistd.h>

#define MAX_SIZE 100

int main() {

    int fd = open("Test.txt", O_RDONLY);
    if(fd == -1) {
        printf("打开失败\n");
        return 1;
    }else 
    printf("打开成功\n");

    char buf[MAX_SIZE] = {0};
    int n = read(fd, buf, sizeof(buf));

    printf("%s\n", buf);
    printf("%d\n", n);

    fd = open("Test.txt", O_RDWR);
    char buf_WR[MAX_SIZE] = "This world is so bad!";
    n = write(fd, buf_WR, 25);
    printf("%s\n", buf_WR);
    printf("%d\n", n);
    char buf_WR1[MAX_SIZE] = "666666666";
    n = read(fd, buf, sizeof(buf));
    printf("%s\n", buf_WR1);
    printf("%d\n", n);

    n = write(fd, buf_WR1, 25);
    printf("%s\n", buf_WR1);
    printf("%d\n", n);
    //char buf_WR2[MAX_SIZE] = "This world is so bad!";
    n = write(fd, buf_WR, 25);
    printf("%s\n", buf_WR);
    printf("%d\n", n);


    close(fd);


    return 0;

    return 0;
}