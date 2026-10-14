#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define BUF_SIZE 20

int main() {

    //判断字符串中是否有字符串
    char *InPut = malloc(BUF_SIZE);
    char *OutPut = malloc(BUF_SIZE);
    if(InPut == NULL || OutPut == NULL){
        free(InPut);
        free(OutPut);
        return 1;
    }

    strcpy(InPut, "Goooole");
    (strstr(InPut, "ole") != NULL) ? printf("包含字符串") : printf("不包含字符串");

    free(InPut);
    free(OutPut);
    
    return 0;
}