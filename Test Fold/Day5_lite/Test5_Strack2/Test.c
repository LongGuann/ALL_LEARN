#include <stdio.h>
#include <string.h>
#include <stdlib.h>

// 链栈节点结构体
typedef struct StrackNode
{
    int data;
    struct StrackNode *next;
} StrackNode;

// 创建链栈结构体 --实际上是创建了一个链栈节点,其中写入入栈的数据
StrackNode *createStrackNode(int data) {
    StrackNode *newNode = malloc(sizeof(StrackNode));
    if(newNode == NULL) { printf("节点空间申请失败\n"); return NULL; }
    newNode->data = data;
    newNode->next = NULL;

    return newNode;
}

// 初始化链栈
StrackNode *StrackInit() {
    return createStrackNode(-1);
    // printf("链栈初始化完成!%p\n", createStrackNode(-1));
}

// 入栈 
void push(StrackNode *strack_head, int data) {
    StrackNode *newNode = createStrackNode(data);   
    newNode->next = strack_head->next;  // 本质上是将新节点放在头节点之后
    strack_head->next = newNode;
}

// 遍历栈
void traverseStack(StrackNode *stack)
{
    StrackNode *tmp = stack->next;
    if (tmp == NULL)
    {
        printf("Stack is empty\n");
        return;
    }
    printf("Stack elements: ");
    
    while (tmp != NULL)
    {
        printf("%d ", tmp->data);
        tmp = tmp->next;
    }
    printf("\n");
}

int main() {
    
    StrackNode *strack = StrackInit();

    push(strack, 11);
    push(strack, 22);
    traverseStack(strack);

    return 0;
}

