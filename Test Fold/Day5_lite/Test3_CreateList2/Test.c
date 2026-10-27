#include <stdio.h>
#include <string.h>
#include <stdlib.h>

// 节点结构体
typedef struct Node {
    int data; //节点数据域
    struct Node *prev;  // 前驱节点
    struct Node *next;  // 后继节点
}Node;

// 创建节点
Node *creatNode(int data) {
    Node *newNode = malloc(sizeof(Node));
    if(newNode == NULL) {
        printf("节点创建失败!");
        return NULL;
    }

    newNode->data = data;
    newNode->prev = NULL;
    newNode->next = NULL;
    return newNode;
}

// 创建双向循环链表
Node *creatList() {
    Node *head = creatNode(-1); // 创建头节点,节点数据值无意义

    head->next = head;
    head->prev = head;          // 头节点的前驱和后继都指向它自己

    return head;
}

// 检查链表是否为空
int isEmpty(Node *head) {
    return head->next == head;  // 如果头节点的下一个节点仍然指向本身, 说明链表为空
}

// 遍历并打印链表元素
void traverseList(Node *head) {
    printf("链表元素为:");
    if(isEmpty(head)) {
        printf("链表为空!\n");
        return;
    }

    Node *tmp = head->next;
    while(tmp != head) {
        printf("%d ", tmp->data);
        tmp = tmp->next;
    }

    printf("\n");   // 把打印元素冲出缓冲区
}

// 插入链表节点 ---> 任意节点后
void insertAfter(Node *prev_node, int data) {  // 参数一: 要插入节点的前驱节点 参数二: 要插入新节点的数据 
    Node *new_node = creatNode(data);   // 通过传入数据创建新节点

    prev_node->next->prev = new_node;   // 将传入节点的下一个节点的前驱节点指向新节点
    new_node->next = prev_node->next;   // 将新节点的后继节点指向为传入节点的后继节点
    prev_node->next = new_node;         // 将传入节点的后继节点指向新节点
    new_node->prev = prev_node;         // 将新节点的前驱节点指向传入节点
}

// 插入链表元素 ---> 头插法? 
void insertAfter_Head(Node *head, int data) {    // 参数一: 链表头节点 参数二: 写入数据
    insertAfter(head, data);
}

// 插入链表节点 ---> 在任意指定节点之前
void insertBefore(Node *current_node, int data) {
    Node *new_node = creatNode(data);

    current_node->prev->next = new_node;
    new_node->prev = current_node->prev;
    current_node->prev = new_node;
    new_node->next = current_node;
}

// 插入链表元素 ---> 尾插法?
void insertBefore_Tail(Node *head, int data) {
    insertBefore_Tail(head,data);
}


// 查找节点
Node *findListNode(Node *head, int data) {
    if(isEmpty(head)) {
        printf("链表为空!\n");
    }

    Node *tmp = head;
    while(tmp->next != head) {    // 遍历节点直到tmp->data == data ------> 已经找到节点,返回该节点
        if(tmp->data == data) {
            printf("已找到该节点: %d\n", tmp->data);
            return tmp;     
        }
        tmp = tmp->next;    // 如果当前节点不是需要节点, 指向下一个节点
    }
    return NULL;    // 未找到指定节点, 返回空值
}

// 删除双向循环链表节点
Node *DeleteNode(Node *node) {
    if(node == NULL) return NULL;

    node->prev->next = node->next;
    node->next->prev = node->prev;
    
    node->prev = NULL;
    node->next = NULL;
    printf("已经删除掉该节点: %d\n", node->data);
    return node;
}

// 销毁链表
void DeleteList(Node *head) {
    if(isEmpty(head)) return;
    Node *tmp = head->next;
    while(tmp != head) {
        Node *Save_node = tmp->next;
        tmp->prev = tmp->next;
        free(tmp);
        tmp = Save_node;
    }

    head->prev = head->next;
    free(head);
}

int main() {
    Node *CreatList_First = creatList();

    // 头插插入数据
    insertAfter(CreatList_First, 11);
    insertAfter(CreatList_First, 22);
    traverseList(CreatList_First);
    // 尾插插入数据
    insertBefore(CreatList_First, 33);
    insertBefore(CreatList_First, 44);
    traverseList(CreatList_First);
    // 指定节点插入数据
    insertAfter(CreatList_First->next, 55);
    traverseList(CreatList_First);
    insertAfter(findListNode(CreatList_First, 33), 66);
    traverseList(CreatList_First);

    // 查找节点
    findListNode(CreatList_First, 33);

    // 删除节点 ---> 创建一个新节点接收删除的节点(如果节点还有作用) ---> 也可以直接释放掉
    Node *CreatList_Second = DeleteNode(findListNode(CreatList_First,66));
    traverseList(CreatList_First);

    printf("%d\n", CreatList_Second->data);
    
    // 将接受到的节点重新插入到原链表中
    insertBefore(CreatList_First, CreatList_Second->data);
    traverseList(CreatList_First);

    // 销毁链表
    DeleteList(CreatList_First);
    CreatList_First = NULL;

    printf("%p \n", CreatList_First);  

    return  0;
}