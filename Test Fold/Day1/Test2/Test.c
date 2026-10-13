#include <stdio.h>
#include <stdlib.h>
#include <string.h>

int main() {
    char *Input = (char *)malloc(20);
    char *Output = (char *)malloc(20);

    if(Input == NULL) return 1;
    if(Output == NULL) return 1;

    printf("请输入字符串");
    fgets(Input, 20, stdin);

    // 如果输入字符中有空白,清楚空白后输出
    int flag_In = 0;
    int flag_Out = 0;
    while(Input[flag_In] != '\0') {
        if(Input[flag_In] != ' ') {
            Output[flag_Out] = Input[flag_In];
            flag_Out++;
        }
        flag_In++;
    }
    Output[flag_Out] = '\0';

    printf("%s", Output);

    free(Input);
    free(Output);

    return 0;
}