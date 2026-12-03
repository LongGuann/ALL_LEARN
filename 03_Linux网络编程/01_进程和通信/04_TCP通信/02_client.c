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

static void Test_01_client(void) {
    int listen_fd = socket(AF_INET, SOCK_STREAM, 0);

    struct sockaddr_in server_addr;
    server_addr.sin_family = AF_INET;
    server_addr.sin_port = htons(SERVER_PORT);
    server_addr.sin_addr.s_addr = inet_addr("192.168.171.28");

    int res = connect(listen_fd, (struct sockaddr *)&server_addr, sizeof(server_addr));
    if(res == -1) {
        puts("服务器连接失败");
        return;
    }
    printf("服务器连接成功\n");

    while(1) {
        printf("请输入要发送给服务器的数据: ");
        char buf[BUF_SIZE] = {0};
        fgets(buf, sizeof(buf), stdin);
        buf[strcspn(buf, "\n")] = 0;

        send(listen_fd, buf, strlen(buf), 0);
    }

    printf("clien end\n");
}

int main() {

    Test_01_client();

    return 0;
}