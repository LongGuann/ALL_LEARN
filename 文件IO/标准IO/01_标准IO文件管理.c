#include "myhead.h"

#define SIZE 100

int main() {

    FILE *fp = fopen("create_test.txt", "a+");
    if(fp == NULL) {puts("打开失败"); return -1;}
    puts("文件打开成功");

    fseek(fp, 0, SEEK_SET);
    // 读取信息
    char buf[SIZE] = {0};
    fread(buf, SIZE, 1, fp);

    printf("%s\n", buf);

    // 写入
    char *p = "World";
    fwrite(p, 5, 1, fp);

    fseek(fp, 0, SEEK_SET);
    fread(buf, SIZE, 1, fp);
    printf("%s\n", buf);

    fclose(fp);

    return 0;
}