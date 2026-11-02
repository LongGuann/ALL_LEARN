#include <stdio.h>
#include <stdlib.h>
#include <string.h>

int main() {

    char *input = (char *)malloc(20); //申请char类型的堆内存空间
    
    if (input == NULL) {              //判断对空间是否申请成功,如果失败结束程序
        return 1;
    }

    char KeyInput[20];
    printf("请输入字符串(20以内)");
    scanf("%s", KeyInput);

    strcpy(input, KeyInput);        // 将输入内容拷贝进input变量所指向的空间

    int flag = 0;                     // 定义了一个标志变量
    while (input[flag] != '\0') {     // 循环判断是否结束字符串
        if (input[flag] == 'a') {     // 如果遇到'a',替换为'*'
            input[flag] = '*';        
        }
        if (input[flag] == 'b') {
            input[flag] = '#';
        }
        if (input[0] == 'x') {
            return 0;
        }
        flag++;                       // 每次循环后标志位加一,推进进程
    }

    printf("%s\n", input);
    free(input);                      // 释放堆
    return 0;
}