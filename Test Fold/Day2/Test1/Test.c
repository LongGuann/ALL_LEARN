#include <stdio.h>
#include <string.h>
#include <stdlib.h>

#define BUF_SIZE 20

int main () {
    // 字符串压缩算法------如果字符串未压缩,返回原始字符串
    // 假设aabbbccc -----> 输出2a3b3c

    char *InPut = malloc(BUF_SIZE);  // 申请一块堆空间给字符指针变量
    
    if(InPut == NULL){
        return 1;
    }

    fgets(InPut, BUF_SIZE, stdin);  // 键盘输入字符串
    // if (fgets(InPut, BUF_SIZE, stdin) == NULL) { free(InPut); return 1; }
    // 上文是对fgets做空写入检查,如果返回为空值,此时应当释放堆空间并且结束进程

    InPut[strcspn(InPut, "\n")] = '\0';

    int Flag = 1;                   // 准备一个标志位作为指针的基底,方便内容的推进
    int Num_Char = 1;               // 准备了压缩数字变量,用来记录重复出现的字符个数
    int InPut_Len = strlen(InPut);
    while(Flag <= InPut_Len){   // 循环次数需要小于等于字符串的长度
        if (InPut[Flag] == InPut[Flag - 1]) // 一次判定字符串当前字符和前一个字符是否相同, 如果字符相同, 则计数加一
        {
            Num_Char++;

        }else if(InPut[Flag] != InPut[Flag - 1] || InPut[Flag] == '\0'){    // 如果当前字符与前一个字符不同,进入第二判定阶段
            if (Num_Char == 1)  // 嵌入一个if循环判定当前计数, 如果计数为原始值, 证明无重复, 则不压缩显示, 直接打印当前字符
            {
                printf("%c", InPut[Flag-1]);
            }else{              // 如果计数发生了变化, 首先打印前一套计数的压缩个数和前一个字符串
                printf("%d", Num_Char);
                printf("%c", InPut[Flag-1]);
                Num_Char = 1;   // 计数回归原始值. 开始第二轮字符压缩计算
            }  
        }  
        Flag++;                 // 标志位始终向后推进, 更新当前判定的字符
    }
    printf("\n");

    free(InPut);

    return 0;
}