#include "myhead.h"

int main(int argc, char **argv) {

    if(argc < 2) {
        puts("传递函数");
        return -1;
    }

    struct stat info;
    stat(argv[1], &info);

    if(S_ISREG(info.st_mode)) {
        puts("普通文件");
    }else if(S_ISDIR(info.st_mode)) {
        puts("目录文件");
    }else if(S_ISCHR(info.st_mode)) {
        puts("字符设备文件");
    }
    return 0;
}