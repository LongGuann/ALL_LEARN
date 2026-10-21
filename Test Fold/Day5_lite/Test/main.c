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

// 判断表是否满
int isFullSequenceList(SequenceList *s){
    return s->capacity == s->size;    // 如果表满返回1, 否则返回0;
}

// 插入元素算法
int InsertSequenceList(SequenceList *s, int index, int vaule) {
    if(isFullSequenceList(s) == 1) {
        printf("表满,无法插入元素!\n");
        return -1;
    }
    if(index < 0 || index > s->size){   // 如果下标小于0, 或者下标大于当前数据表的大小,
        printf("插入位置无效!\n");
        return -1;
    }
    // 循环到下标位置插入(减循环)
    for(int i = s->size; i >= index; i--) {
        s->data[i + 1] = s->data[i];
    }
    // 退出循环后 空出下标位置 对下标位置赋值
    s->data[index] = vaule;
    s->size++;  // 增加元素以后, 表中元素个数加一
    return 0;
}

// 头插法
void HeadInsertSequenceList(SequenceList *s, int value) {
    InsertSequenceList(s, 0, value);
}

// 尾插法
void TailInsertSequenceList(SequenceList *s, int value) {
    InsertSequenceList(s, s->size, value);
}

// 删除元素
void DeleteSequenceList(SequenceList *s, int index) {
    if(index < 0 || index >s->size) {
        printf("删除位置无效!");
        return;
    }

    for(int i = index; i <= s->size; i++){  // 直接让后面的元素覆盖当前元素
        s->data[i] = s->data[i + 1];
    }

    s->data[s->size] = 0;   // 删除元素后, 清楚最后一位数据
    s->size--;  // 元素个数减一
}

// 头删
void HeadDeleteSequenceList(SequenceList *s) {
    DeleteSequenceList(s, 0);
}

// 尾删
void TailDeleteSequenceList(SequenceList *s) {
    DeleteSequenceList(s, s->size -1);
}


int main() {
    // 初始化顺序表结构体
    SequenceList *SequenceList_first = SequenceListInit(6);
    TraverSequenceList(SequenceList_first);

    // 插入
    InsertSequenceList(SequenceList_first, SequenceList_first->size, 1);
    InsertSequenceList(SequenceList_first, SequenceList_first->size, 4);
    InsertSequenceList(SequenceList_first, SequenceList_first->size, 5);
    InsertSequenceList(SequenceList_first, SequenceList_first->size, 6);
    TraverSequenceList(SequenceList_first);
    // 头插和尾插
    HeadInsertSequenceList(SequenceList_first, 2);
    TailInsertSequenceList(SequenceList_first, 3);
    TraverSequenceList(SequenceList_first);

    // 删除
    DeleteSequenceList(SequenceList_first, 1);
    TraverSequenceList(SequenceList_first);
    // 头删和尾删
    HeadDeleteSequenceList(SequenceList_first);
    TraverSequenceList(SequenceList_first);
    TailDeleteSequenceList(SequenceList_first);
    TraverSequenceList(SequenceList_first);

    return 0;
} 
