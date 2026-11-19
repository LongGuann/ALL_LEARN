#include "myhead.h"

// 定义消息队列结构体
struct msgbuf
{
    long mtype;
    char mext[100];
};


int main () {

    key_t key = ftok(".", 10);
    printf("key %d\n", key);

    int msgid = msgget(key, IPC_CREAT | 0666);
    printf("msqid %d\n", msgid);
    
    struct msgbuf data;
    // 发送
    // strcpy(data.mext, "hello");
    // data.mtype = 10;
    // msgsnd(msgid, &data, strlen(data.mext), 0);

    // 读取
    // memset(&data, 0 ,sizeof(data));
    // msgrcv(msgid, &data, sizeof(data.mext), 10, 0);
    // printf("buf:%s\n", data.mext);

    // 删除
    msgctl(msgid, IPC_RMID, NULL);

    return 0;
}