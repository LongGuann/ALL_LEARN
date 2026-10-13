#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define BUF_SIZE 20

int main() {

    // 字符串拼接

    char *InPut_One = malloc(BUF_SIZE);
    char *InPut_Two = malloc(BUF_SIZE);
    char *OutPut = malloc(BUF_SIZE * 2);

    if(InPut_One == NULL || InPut_Two == NULL || OutPut == NULL) {
        free(InPut_One);
        free(InPut_Two);
        free(OutPut);
        return 1;
    }

    // 首先自定义两组字符串

    strcpy(InPut_One, "ABC");   // 拷贝"内容"进堆内存，指针本身不动
    strcpy(InPut_Two, "DEF");

    int len_one = strlen(InPut_One);
    int len_two = strlen(InPut_Two);

    int flag = 0;                          // 统一的写指针，只往后走
    for (int i = 0; i < len_one; i++) { OutPut[flag] = InPut_One[i]; flag++; }
    for (int j = 0; j < len_two; j++) { OutPut[flag] = InPut_Two[j]; flag++; }
    OutPut[flag] = '\0';                   // 全部拼完，统一加终止符

    printf("%s\n", OutPut);

    free(OutPut);
    free(InPut_One);
    free(InPut_Two);
    return 0;
}