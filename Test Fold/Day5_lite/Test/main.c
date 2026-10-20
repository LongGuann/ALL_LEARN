#include <stdio.h>
#include <stdlib.h>
#include <string.h>


//  创建数据表结构体
typedef struct SequenceList
{
    int capacity;   // 定义顺序表的容量
    int size;       // 定义当前数据表的大小
    int *data;      // 数据入口
}SequenceList;

// 遍历顺序表
void TraverSequenceList(SequenceList *s) {
    printf("当前数据表的容量为%d, 元素个数为%d, 元素列表: ", s->capacity, s->size);
    for (int i = 0; i < s->capacity; i++)
    {
        printf("%d ", s->data[i]);
    }
    printf("\n");
}

// 初始化顺序表
SequenceList *SequenceListInit(int capacity) { 
    SequenceList *s = (SequenceList *)malloc(sizeof(SequenceList));
    if(s == NULL){
        free(s);
        printf("结构体指针申请失败!!!");
        return NULL;
    }

    s->capacity = capacity; // 写入表的容量
    s->size = 0;            // 默认初始大小为0;
    s->data = (int *)malloc(sizeof(int) * capacity); // 申请一份堆空间, 大小为传入表容量大小 * 每个数据类型的大小
    if(s->data == NULL){
        printf("顺序表的数据内存分配失败!!");
        free(s);    // 释放结构体内存
        return NULL;
    } 
    memset(s->data,0, capacity * sizeof(int));  // 初始化数据为0
    // for(size_t i = 0; i <= s->capacity; i--){s->data[i] = 0;}
    // 等价于-----> s->data = (int *)calloc(capacity, sizeof(int)); // 可以免去赋值清零, 并且同时检查了赋值溢出

    return s;   // 返回初始完成的数据表
}

int main() {

    SequenceList *SequenceList_first = SequenceListInit(5);
    TraverSequenceList(SequenceList_first);

    return 0;
} 
