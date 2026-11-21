#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define BUF_SIZE 20

int main() {

    //字符串重复删除 ls: goooooole ----> gole
    char *InPut = malloc(BUF_SIZE);
    char *OutPut = malloc(BUF_SIZE);
    if(InPut == NULL || OutPut == NULL){
        free(InPut);
        free(OutPut);
        return 1;
    }

    strcpy(InPut, "Goooole");

    int Flag_In = 0;
    int Flag_Out = 0;
    
    OutPut[Flag_Out] = InPut[Flag_In];
    while (InPut[Flag_In] != '\0')
    {   
        Flag_In++;
        if(InPut[Flag_In] != InPut[Flag_In - 1]){
            OutPut[++Flag_Out] = InPut[Flag_In];
        }
    }
    
    OutPut[Flag_Out] = '\0';
    printf("%s\n",OutPut);

    free(InPut);
    free(OutPut);
    
    return 0;
}