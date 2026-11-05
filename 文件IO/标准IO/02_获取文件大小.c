#include "myhead.h"

#define SIZE 100

int getFailSize(FILE *fd);

int main() {

    FILE *fd = fopen("1.txt", "r");
    if(fd == NULL) {
        perror("fd open failed\n");
        return -1;
    }
    puts("文件打开成功");

    getFailSize(fd);

    return 0;
}

int getFailSize(FILE *fd) {
    char fd_buf[SIZE] = {0};

    fseek(fd, 0, SEEK_SET);

    fread(fd_buf, SIZE, 1, fd);

    int fileSize = ftell(fd);

    printf("当前文件大小为%d\n", fileSize);

    printf("当前文件内容为:%s\n", fd_buf);
    
    return fileSize;
}

