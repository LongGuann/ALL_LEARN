#include <stdio.h>
#include <string.h>
#include <stdlib.h>

// 创建顺序栈结构体 数据----栈顶指针-----栈容量
typedef struct  Strack
{
    int *data;  // 栈数据数组
    int top;    // 栈顶索引
    int capacity;   // 栈容量
} Strack;

// 初始化栈结构体   传入栈容量参数
Strack *StrackInit(int capacity) {
    // 申请栈空间
    Strack *newStrack = malloc(sizeof(Strack));
    if(newStrack == NULL) { 
        printf("The newStrack malloc is Failed");
        return NULL;
    }

    //初始化栈内容
    newStrack->capacity = capacity;
    newStrack->top = -1;

    newStrack->data = malloc(sizeof(int) * capacity);   // 数组容量大小应该是数组类型 *数组容量
    if(newStrack->data == NULL) {
        printf("The Strack Data malloc is Failed");
        free(newStrack->data);
        free(newStrack);
        return NULL;
    }
    // memset(newStrack->data, 0, capacity * sizeof(int));

    return newStrack;

}

// 判断栈是否为空
int isEmpty(Strack *strack) {
    return strack->top == -1;
}

// 判断栈是否满
int isFull(Strack *strack) {
    return strack->top == strack->capacity - 1; // 数组中下标从0计算
}

// 遍历并打印栈中元素
void strackPrint(Strack *strack) {
    if(isEmpty(strack) == 1) { printf("栈空\n"); return;}
    printf("栈内元素为: ");
    for(int i = 0; i <= strack->top; i++) {
        printf("%d ", strack->data[i]);
    }
    printf("\n");
}

// 访问栈顶元素
int topStrack(Strack *strack) {
    printf("当前栈顶元素为%d ", strack->data[strack->top]);
}

// 入栈
void pushStrack(Strack *strack, int value) {
    if(isFull(strack) == 1) { printf("栈满, 无法入栈\n"); return; }
    strack->data[strack->top + 1] = value;
    strack->top++;
    topStrack(strack);
}

// 出栈
void popStrack(Strack *strack) {
    if(isEmpty(strack) == 1) { printf("栈空, 无法出栈"); return; }
    strack->data[strack->top + 1] = 0;
    strack->top--;
    topStrack(strack);
}

int main() {

    // 初始化栈
    int strackCapacity = 10;
    Strack *strackFirst = StrackInit(strackCapacity);

    strackPrint(strackFirst);
    // 入栈
    pushStrack(strackFirst, 11);
    pushStrack(strackFirst, 22);
    strackPrint(strackFirst);
   
    //出栈
    popStrack(strackFirst);
    strackPrint(strackFirst);


    return 0;
}