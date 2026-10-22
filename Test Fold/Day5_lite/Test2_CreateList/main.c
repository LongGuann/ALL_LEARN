#include <stdio.h>
#include <string.h>
#include <stdlib.h>

// 定义一个链表结构体
typedef struct Node
{
    int data;           // 定义一个数据域
    struct Node *next;  // 定义一个后置指针域
} Node;

// 创建链表节点
Node *CreateNode(int data) {
    Node *NewNode = malloc(sizeof(Node));
    if(NewNode == NULL) {
        free(NewNode);
        printf("memory failed!\n");
        return NULL;
    }

    NewNode->data = data;
    NewNode->next = NULL;

    return NewNode;
}

// 创建链表
Node *CreateList() {
    Node *Head = CreateNode(-1);    // 创建头节点
    return Head;
}

// 遍历链表
void traverseList(Node *Head) {
    Node *tmp = Head->next;
    if(tmp == NULL) {
        printf("链表为空! \n");
        return;
    }

    while(tmp != NULL) {
        printf("%d ", tmp->data);
        tmp = tmp->next;
    }
    printf("\n");
}

// 插入链表
void InsertCreateList(Node *prevNode, Node *NewNode) {   // 第一个参数传入指定节点 第二个参数传入新节点
    NewNode->next = prevNode->next; // 将新节点插入到指定节点后
    prevNode->next = NewNode;
}

// 头插
void HeadInsertCreateList(Node *HeadNode, Node *NewNode) {  // 第一个参数传入头节点 第二个参数传入CreateNote(data)
    InsertCreateList(HeadNode, NewNode);
}

// 尾插
void tailInsertCreateList(Node *HeadNode, Node *NewNode) {  // 第一个参数传入头节点 第二个参数传入CreateNote(data)
    // 定义一个指针指向头节点
    Node *tmp = HeadNode;
    while(tmp->next != NULL) {    // 循环遍历直到尾节点 ----> tmp->next = NULL
        tmp = tmp->next;
    }
    InsertCreateList(tmp, NewNode);
}

// 查找节点
Node *FindNode(Node *head, int data) {
    Node *tmp = head;

    if(tmp == NULL) {
        printf("链表为空! \n");
    }
    while(tmp != NULL) {    // 遍历节点直到tmp->data == data ------> 已经找到节点,返回该节点
        if(tmp->data == data) {
            printf("已找到该节点: %d\n", tmp->data);
            return tmp;     
        }
        tmp = tmp->next;    // 如果当前节点不是需要节点, 指向下一个节点
    }
    return NULL;    // 未找到指定节点, 返回空值
}

// 删除节点 缺点:只能删除指定元素对应的第一个节点
void DelNode_data(Node *head, int data) {    // 删除节点传入第一个参数是链表头节点, 第二个参数是需要删去节点存放的数据
    Node *tmp = head;   // 定义一个临时节点接受传入头节点的参数
    while (tmp->next != NULL && tmp->next->data != data)    // 循环直到找到tmp->next存放的data和需要删除的data相同为止
    {
        tmp = tmp->next;
    }
    if(tmp->next == NULL) {
        printf("未找到所需删除的节点---->%d\n", data);
        return;
    }   // 如果tmp->next指向空,直接返回

    Node *Del_node = tmp->next;     // 定义一个删除节点存放需要删除的节点
    tmp->next = Del_node->next;     // 将当前节点的下一个节点更换为下一个节点的下一个节点(也就是说所需删除节点的下一个节点)
    free(Del_node);                 // 释放删除节点,防止占用空间  
}

// 删除节点 按照下标删除----对应真实节点
void DelNode_Index(Node *head, int index) { // 按照下标删除节点 给定的第一个参数是链表头节点, 第二个参数是下标
    if(index < 0) return;   // 如果下标小于0, 退出程序
    Node *tmp = head;       // 定义一个临时节点接受传入头节点的参数
    for(int i = 0; i < index && tmp->next != NULL; i++) {   // 循环遍历直到tmp->next指向空或者i小于index为止
        tmp = tmp->next;
    }
    if(tmp->next == NULL) return;   // 如果tmp->next指向空,直接返回

    Node *Del_node = tmp->next;     // 定义一个删除节点存放需要删除的节点
    tmp->next = Del_node->next;     // 将当前节点的下一个节点更换为下一个节点的下一个节点(也就是说所需删除节点的下一个节点)
    free(Del_node);                 // 释放删除节点,防止占用空间
}


int main() {
    Node *CreateList_First = CreateList();    
    traverseList(CreateList_First);

    // 插入节点
    InsertCreateList(CreateList_First, CreateNode(11));
    traverseList(CreateList_First);
    InsertCreateList(CreateList_First, CreateNode(22));
    traverseList(CreateList_First);

    // 头插
    HeadInsertCreateList(CreateList_First, CreateNode(33));
    HeadInsertCreateList(CreateList_First, CreateNode(33));
    traverseList(CreateList_First);
    // 尾插
    tailInsertCreateList(CreateList_First, CreateNode(44));
    traverseList(CreateList_First);

    // 查找节点
    FindNode(CreateList_First, 22);

    // 删除节点
    DelNode_data(CreateList_First, 33);
    traverseList(CreateList_First);

    //按照下标删除节点
    DelNode_Index(CreateList_First, 0); 
    traverseList(CreateList_First); // 删除第一个节点

    return 0;
}