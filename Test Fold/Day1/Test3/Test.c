#include <stdio.h>
#include <string.h>
#include <stdlib.h>

#define BUF_SIZE 20

// 倒叙输出字符串
int main() {

    char *InPut = malloc(BUF_SIZE);
    if(InPut == NULL) return 1;
    char *Output = malloc(BUF_SIZE);
    if(Output == NULL) return 1;

    fgets(InPut, BUF_SIZE, stdin); // 接受键盘输入
    InPut[strcspn(InPut, "\n")] = '\0';

    int Flag_In = 0;
    int Flag_Out = strlen(InPut) - 1;
    while(InPut[Flag_In] != '\0'){
        Output[Flag_Out] = InPut[Flag_In];
        Flag_In++;
        Flag_Out--;
    }

    Output[strlen(InPut)] = '\0';

    // InPut[strcspn(InPut, "\n")] = '\0';            // 去掉 fgets 留下的换行符
    ////////-----===----List2

    // int len = strlen(InPut);
    // for (int i = 0; i < len; i++) {
    //     Output[i] = InPut[len - 1 - i];            // 结果第 i 位 = 原来的第 len-1-i 位
    // }
    // Output[len] = '\0';                            // 终止符 = 最后一个字符下标 + 1
    //////// ----==---List3
    
    // > int len = strlen(InPut);
    // > for (int i = 0; i < len / 2; i++) {
    // >     char t = InPut[i];
    // >     InPut[i] = InPut[len - 1 - i];
    // >     InPut[len - 1 - i] = t;
    // > }
    printf("%s\n", Output);

    free(InPut);
    free(Output);

    return 0;
}