#include <arpa/inet.h>
#include <errno.h>
#include <netinet/in.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/socket.h>
#include <unistd.h>
#include <pthread.h>

#define SERVER_PORT 8888
#define BUF_SIZE 1024

static void Test_01_servers(void) {
    // 建立监听套接字 AF_INET = IPV4, SOCK_STREAM = TCP
    int listen_fd = socket(AF_INET, SOCK_STREAM, 0);

    // 设置服务器地址和端口
    struct sockaddr_in server_addr;

    // 清零
    memset(&server_addr, 0, sizeof(server_addr));
    server_addr.sin_family = AF_INET;
    server_addr.sin_port = htons(SERVER_PORT);
    server_addr.sin_addr.s_addr = inet_addr("192.168.171.28");

    // 绑定地址和端口
    bind(listen_fd, (struct sockaddr *)&server_addr, sizeof(server_addr));

    // 开启监听
    listen(listen_fd, 128);

    printf("[Server] 正在监听 %s/%d", inet_ntoa(server_addr.sin_addr), ntohs(server_addr.sin_port));

    // 准备地址和端口结构体, 存储新连接的客户端地址
    struct sockaddr_in new_cline_addr;
    socklen_t new_cline_addr_len = sizeof(new_cline_addr);

    // 阻塞等待客户端连接
    puts("阻塞等待客户端连接");
    int new_cline_fd = accept(listen_fd, (struct sockaddr *)&new_cline_addr, &new_cline_addr_len);
    printf("客户端已连接: new_cline_fd: %d\n", new_cline_fd);
    printf("客户端地址: %s/%d", inet_ntoa(new_cline_addr.sin_addr), ntohs(new_cline_addr.sin_port));

    // 阻塞接收客户端消息
    char buf[BUF_SIZE] = {0};
    puts("阻塞接受客户端消息");
    int ret = recv(new_cline_fd, buf, sizeof(buf), 0);
    if(ret == 0) printf("客户端%d主动断开连接\n", new_cline_fd);
    else if(ret == -1) puts("接收失败");
    else printf("接收到来自客户端%d的消息: %s\n", new_cline_fd, buf);

    puts("server end");
}

static void Test_02_servers_recv(void) {
    // 建立监听套接字 AF_INET = IPV4, SOCK_STREAM = TCP
    int listen_fd = socket(AF_INET, SOCK_STREAM, 0);

    // 设置服务器地址和端口
    struct sockaddr_in server_addr;

    // 清零
    memset(&server_addr, 0, sizeof(server_addr));
    server_addr.sin_family = AF_INET;
    server_addr.sin_port = htons(SERVER_PORT);
    server_addr.sin_addr.s_addr = inet_addr("192.168.171.28");

    // 绑定地址和端口
    bind(listen_fd, (struct sockaddr *)&server_addr, sizeof(server_addr));

    // 开启监听
    listen(listen_fd, 128);

    printf("[Server] 正在监听 %s/%d", inet_ntoa(server_addr.sin_addr), ntohs(server_addr.sin_port));

    // 准备地址和端口结构体, 存储新连接的客户端地址
    struct sockaddr_in new_cline_addr;
    socklen_t new_cline_addr_len = sizeof(new_cline_addr);

    // 阻塞等待客户端连接
    puts("阻塞等待客户端连接");
    int new_cline_fd = accept(listen_fd, (struct sockaddr *)&new_cline_addr, &new_cline_addr_len);
    printf("客户端已连接: new_cline_fd: %d\n", new_cline_fd);
    printf("客户端地址: %s/%d", inet_ntoa(new_cline_addr.sin_addr), ntohs(new_cline_addr.sin_port));

    // 阻塞接收客户端消息

    puts("阻塞接受客户端消息");
    while(1) {
        char buf[BUF_SIZE] = {0};
        int ret = recv(new_cline_fd, buf, sizeof(buf), 0);
        if(ret == 0) {printf("客户端%d主动断开连接\n", new_cline_fd); break;}
        else if(ret == -1) puts("接收失败");
        else printf("接收到来自客户端%d的消息: %s\n", new_cline_fd, buf);
    }

    puts("server end");
}

static void Test_03_servers_recv(void) {
    // 建立监听套接字 AF_INET = IPV4, SOCK_STREAM = TCP
    int listen_fd = socket(AF_INET, SOCK_STREAM, 0);

    // 设置服务器地址和端口
    struct sockaddr_in server_addr;

    // 清零
    memset(&server_addr, 0, sizeof(server_addr));
    server_addr.sin_family = AF_INET;
    server_addr.sin_port = htons(SERVER_PORT);
    server_addr.sin_addr.s_addr = inet_addr("192.168.171.28");

    // 绑定地址和端口
    bind(listen_fd, (struct sockaddr *)&server_addr, sizeof(server_addr));

    // 开启监听
    listen(listen_fd, 128);

    printf("[Server] 正在监听 %s/%d", inet_ntoa(server_addr.sin_addr), ntohs(server_addr.sin_port));

    // 准备地址和端口结构体, 存储新连接的客户端地址
    struct sockaddr_in new_cline_addr;
    socklen_t new_cline_addr_len = sizeof(new_cline_addr);

    // 持续等待连接
    while (1)
    {
        puts("阻塞等待客户端连接中...");
        int new_cline_fd = accept(listen_fd, (struct sockaddr *)&new_cline_addr, &new_cline_addr_len);
        printf("客户端以连接: new_cline_fd = %d\n", new_cline_fd);
        printf("客户端地址为%s/%d\n", inet_ntoa(new_cline_addr.sin_addr), ntohs(new_cline_addr.sin_port));


        // 阻塞接收客户端消息
        puts("阻塞接受客户端消息");
        while(1) {
            char buf[BUF_SIZE] = {0};
            int ret = recv(new_cline_fd, buf, sizeof(buf), 0);
            if(ret == 0) {printf("客户端%d主动断开连接\n", new_cline_fd); break;}
            else if(ret == -1) puts("接收失败");
            else printf("接收到来自客户端%d的消息: %s\n", new_cline_fd, buf);
        }
    }
    puts("server end");
}

// 创建一个接收进程
static void *recv_routine(void *arg) {
    int new_cline_fd = *(int *)arg;

    // 不断接收客户端消息
    while(1) {
        char buf[BUF_SIZE] = {0};
        puts("阻塞接受客户端消息");
        int ret = recv(new_cline_fd, buf, sizeof(buf), 0);
        if (ret == 0) {
            printf("客户端%d主动断开连接\n", new_cline_fd);
            break;
        } else if(ret == -1) puts("接收客户端消息失败");
        else printf("接收到来自客户端%d的消息: %s\n", new_cline_fd, buf);
    }
    close(new_cline_fd);
}

static void Test_04_servers_recv_pthread(void) {
    int listen_fd = socket(AF_INET, SOCK_STREAM, 0);

    struct sockaddr_in server_addr;
    server_addr.sin_family = AF_INET;
    server_addr.sin_port = htons(SERVER_PORT);
    server_addr.sin_addr.s_addr = inet_addr("192.168.171.28");

    bind(listen_fd, (struct sockaddr *)&server_addr, sizeof(server_addr));

    listen(listen_fd, 128);
    printf("服务器监听地址: %s/%d\n", inet_ntoa(server_addr.sin_addr), ntohs(server_addr.sin_port));
    printf("阻塞等待客户端连接\n");
    while(1) {
        struct sockaddr_in new_cline_addr;
        socklen_t new_cline_addr_len = sizeof(new_cline_addr);

        
        int new_cline_fd = accept(listen_fd, (struct sockaddr *)&new_cline_addr, &new_cline_addr_len);
        printf("客户端以连接: new_clien_fd = %d\n", new_cline_fd);
        printf("客户端地址: %s/%d\n", inet_ntoa(new_cline_addr.sin_addr), ntohs(new_cline_addr.sin_port));

        // 创建一个线程接受客户端消息
        pthread_t thread;
        // 创建一个普通线程
        int ret = pthread_create(&thread, NULL, recv_routine, &new_cline_fd);   

    }
    puts("server end");
    close(listen_fd);
}

int main () {

    // Test_01_servers();

    // Test_02_servers_recv();

    // Test_03_servers_recv();

    Test_04_servers_recv_pthread();
    return 0;
}