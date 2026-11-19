#include "myhead.h"

#define PATH "/home/longguan/Desktop/Project mamenage/ALL_LEARN/Learn/Linux网络编程/进程线程和通信/myfifo"

// 有名管道的创建
static void Test_one(void) {
    if(access(PATH, F_OK) != 0) {
        int ret = mkfifo(PATH, 0664);   // 创建一个管道文件
        if(ret == -1) {
            perror("mkfifo");
            return;
        }

        puts("pipo创建成功");
    } else puts("pipo已存在");


}

int main() {
    
    Test_one();

    return 0;
}