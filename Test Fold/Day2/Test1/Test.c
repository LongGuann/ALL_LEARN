#include <stdio.h>
#include <string.h>
#include <stdlib.h>

#define BUF_SIZE 20

int main () {
    // 字符串压缩算法------如果字符串未压缩,返回原始字符串
    // 假设aabbbccc -----> 输出2a3b3c

    char *InPut = malloc(BUF_SIZE);  //
    
    if(InPut == NULL){
        free(InPut);
        return 1;
    }

    fgets(InPut, BUF_SIZE, stdin);
    InPut[strcspn(InPut, "\n")] = '\0';

    int Flag = 1;
    int Num_Char = 1;
    while(Flag <= strlen(InPut)){
        if (InPut[Flag] == InPut[Flag - 1])
        {
            Num_Char++;

        }else if(InPut[Flag] != InPut[Flag - 1] || InPut[Flag] == '\0'){
            if (Num_Char == 1)
            {
                printf("%c", InPut[Flag-1]);
            }else{
                printf("%d", Num_Char);
                printf("%c", InPut[Flag-1]);
                Num_Char = 1;
            }  
        }  
        Flag++;
    }
    printf("\n");

    free(InPut);

    return 0;
}