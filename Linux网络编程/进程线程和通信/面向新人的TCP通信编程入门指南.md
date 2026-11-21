# 面向新人的 Linux TCP 通信编程入门指南（C 语言实战版）

> **适合谁读？**  
> 刚接触 Linux 网络编程、学过基础 C 语言（结构体、指针、数组），想在 **30 分钟内从零写出第一个能互相发消息的 TCP 服务端和客户端**，并且彻底搞懂每一行代码在干嘛的新手同学。

---

## 第一章：先建立直觉——TCP 编程就像“开店接电话”

在写任何代码之前，先把下面这张“开店接电话”的对照表刻在脑子里，后面所有 API 就全都能秒懂：

| 生活场景（客服中心接电话） | 服务端（Server）Socket API | 客户端（Client）Socket API |
| --- | --- | --- |
| 1. 买一部电话机 | `socket()` | `socket()` |
| 2. 办理固定电话号码（IP + 端口） | `bind()` | *(通常省略，系统自动分配临时端口)* |
| 3. 插好电话线，准备接听来电 | `listen()` | — |
| 4. 拿起听筒，等客人打进来 / 拨号打过去 | `accept()`（阻塞等来电） | `connect()`（主动拨号，触发三次握手） |
| 5. 互相说话、听对方说话 | `recv()` / `send()`（或 `read`/`write`） | `send()` / `recv()` |
| 6. 聊完了挂电话 | `close()` | `close()` |

### 一张图看懂服务端与客户端交互流程

```text
          服务端 (Server)                             客户端 (Client)
         ================                            ================
         1. socket()  [买总机]
               |
         2. setsockopt(SO_REUSEADDR)
               |
         3. bind()    [绑定 0.0.0.0:8080]
               |
         4. listen()  [开启来电排队]
               |                                     1. socket()  [买手机]
         5. accept()  [阻塞等待...]                        |
               |   <========= TCP 三次握手 ========= 2. connect() [拨打 127.0.0.1:8080]
               |   (返回专门服务该客人的 conn_fd)           |
               v                                          v
         6. recv()    <======== 发送 "hello" ======= 3. send()
         7. send()    ======== 回复 "hello" =======> 4. recv()
               |                                          |
         8. recv() 返回 0  <==== TCP 四次挥手 ======= 5. close()
         9. close(conn_fd)
```

> **新手最容易迷糊的一个点：为什么服务端有两个 `fd`？**
> - `listen_fd`（监听套接字）：相当于餐厅**门口的迎宾员**，专门负责 `accept()` 接待新客人，**从不用来收发聊天数据**。
> - `conn_fd`（已连接套接字）：`accept()` 每次成功都会返回一个全新的 `fd`，相当于**专门服务这一桌客人的服务员**，所有 `recv()` / `send()` 都要用 `conn_fd`！

---

## 第二章：写代码前必须搞懂的 3 个小知识

### 2.1 什么是 Socket（套接字）？
在 Linux 里遵循“**一切皆文件**”哲学。`socket()` 返回的其实就是一个普通的整数——**文件描述符（File Descriptor，简称 `fd`）**。  
往这个 `fd` 写数据，内核就帮你通过网卡发到网络上；从这个 `fd` 读数据，就是把网卡收到的对方消息拿出来。

### 2.2 网络地址结构体 `struct sockaddr_in`
IPv4 的“地址 + 端口”装在 `struct sockaddr_in` 里（头文件 `<netinet/in.h>`）：

```c
struct sockaddr_in addr;
memset(&addr, 0, sizeof(addr));                  // 第一步：务必清零！
addr.sin_family = AF_INET;                       // IPv4 协议族
addr.sin_port   = htons(8080);                   // 端口号（必须转成网络字节序！）
addr.sin_addr.s_addr = htonl(INADDR_ANY);        // 服务端监听本机所有网卡 (0.0.0.0)
// 客户端指定服务端 IP 时常用：
// inet_pton(AF_INET, "127.0.0.1", &addr.sin_addr);
```

### 2.3 什么是“字节序”？为什么一定要写 `htons()`？
不同 CPU 在内存中存多字节整数的顺序不同：
- **x86/ARM 常见电脑**：**小端序（Little-Endian）**，低位字节存在低地址；
- **TCP/IP 网络协议规定**：统一使用**大端序（Big-Endian，即网络字节序）**。

所以端口号和 IP 放进结构体前，必须做转换（助记：`h` = host 主机，`n` = network 网络，`s` = 16位 short，`l` = 32位 long）：
- `htons(8080)`：把 16 位端口号从主机序转成网络序；
- `ntohs(addr.sin_port)`：收到对方端口时，从网络序转回主机序方便打印；
- `inet_pton()` / `inet_ntop()`：在点分十进制字符串（`"127.0.0.1"`）和二进制网络 IP 之间互转。

---

## 第三章：动手写第一个 TCP 程序（完整可编译运行）

我们写一个最经典的 **TCP Echo（回显）服务器与客户端**：
- 客户端从键盘输入一句话发给服务端；
- 服务端打印出“谁发来的、说了什么”，并原样加上 `[Server Echo]` 前缀回传给客户端；
- 客户端输入 `quit` 或按 `Ctrl+D` 优雅断开。

### 3.1 服务端代码：`tcp_server.c`

```c
#include <arpa/inet.h>
#include <errno.h>
#include <netinet/in.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/socket.h>
#include <unistd.h>

#define SERVER_PORT 8080
#define BUF_SIZE 1024

int main(void) {
    /* 1. 创建监听套接字：AF_INET=IPv4, SOCK_STREAM=TCP */
    int listen_fd = socket(AF_INET, SOCK_STREAM, 0);
    if (listen_fd < 0) {
        perror("socket");
        return EXIT_FAILURE;
    }

    /* 2. 开启端口复用：防止服务端重启时因 TIME_WAIT 报错 Address already in use */
    int opt = 1;
    if (setsockopt(listen_fd, SOL_SOCKET, SO_REUSEADDR, &opt, sizeof(opt)) < 0) {
        perror("setsockopt");
        close(listen_fd);
        return EXIT_FAILURE;
    }

    /* 3. 绑定本机 IP 和端口 */
    struct sockaddr_in server_addr;
    memset(&server_addr, 0, sizeof(server_addr));
    server_addr.sin_family = AF_INET;
    server_addr.sin_addr.s_addr = htonl(INADDR_ANY);  // 监听本机任意网卡
    server_addr.sin_port = htons(SERVER_PORT);        // 务必使用 htons!

    if (bind(listen_fd, (struct sockaddr *)&server_addr, sizeof(server_addr)) < 0) {
        perror("bind");
        close(listen_fd);
        return EXIT_FAILURE;
    }

    /* 4. 开启监听，backlog=128 表示内核已完成握手的等待队列上限 */
    if (listen(listen_fd, 128) < 0) {
        perror("listen");
        close(listen_fd);
        return EXIT_FAILURE;
    }

    printf("[Server] 正在监听 0.0.0.0:%d，等待客户端连接...\n", SERVER_PORT);

    /* 5. 主循环：接受客户端连接 */
    while (1) {
        struct sockaddr_in client_addr;
        socklen_t client_len = sizeof(client_addr);

        int conn_fd = accept(listen_fd, (struct sockaddr *)&client_addr, &client_len);
        if (conn_fd < 0) {
            if (errno == EINTR) continue;  // 被信号中断则重试
            perror("accept");
            break;
        }

        char client_ip[INET_ADDRSTRLEN] = {0};
        inet_ntop(AF_INET, &client_addr.sin_addr, client_ip, sizeof(client_ip));
        uint16_t client_port = ntohs(client_addr.sin_port);
        printf("[Server] 新客户端连入: %s:%u (conn_fd=%d)\n", client_ip, client_port, conn_fd);

        /* 6. 循环收发数据 */
        char buf[BUF_SIZE];
        while (1) {
            ssize_t n = recv(conn_fd, buf, sizeof(buf) - 1, 0);
            if (n > 0) {
                buf[n] = '\0';  // 手动补字符串结束符以便打印
                printf("[Server] 收到 %s:%u 的消息: %s", client_ip, client_port, buf);

                char reply[BUF_SIZE + 32];
                int reply_len = snprintf(reply, sizeof(reply), "[Echo] %s", buf);
                if (send(conn_fd, reply, (size_t)reply_len, 0) < 0) {
                    perror("send");
                    break;
                }
            } else if (n == 0) {
                /* recv 返回 0 表示对端已经优雅关闭了连接（收到 FIN） */
                printf("[Server] 客户端 %s:%u 已断开连接\n", client_ip, client_port);
                break;
            } else {
                if (errno == EINTR) continue;
                perror("recv");
                break;
            }
        }

        /* 7. 切记关闭该客户端的 conn_fd，否则会造成文件描述符泄漏和 CLOSE_WAIT! */
        close(conn_fd);
    }

    close(listen_fd);
    return EXIT_SUCCESS;
}
```

### 3.2 客户端代码：`tcp_client.c`

```c
#include <arpa/inet.h>
#include <netinet/in.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/socket.h>
#include <unistd.h>

#define SERVER_IP "127.0.0.1"
#define SERVER_PORT 8080
#define BUF_SIZE 1024

int main(void) {
    /* 1. 创建客户端套接字 */
    int sock_fd = socket(AF_INET, SOCK_STREAM, 0);
    if (sock_fd < 0) {
        perror("socket");
        return EXIT_FAILURE;
    }

    /* 2. 填写目标服务器地址 */
    struct sockaddr_in server_addr;
    memset(&server_addr, 0, sizeof(server_addr));
    server_addr.sin_family = AF_INET;
    server_addr.sin_port = htons(SERVER_PORT);
    if (inet_pton(AF_INET, SERVER_IP, &server_addr.sin_addr) <= 0) {
        fprintf(stderr, "无效的服务器 IP 地址: %s\n", SERVER_IP);
        close(sock_fd);
        return EXIT_FAILURE;
    }

    /* 3. 发起连接（内核自动触发 TCP 三次握手） */
    if (connect(sock_fd, (struct sockaddr *)&server_addr, sizeof(server_addr)) < 0) {
        perror("connect");
        close(sock_fd);
        return EXIT_FAILURE;
    }

    printf("[Client] 已连接到 %s:%d，输入内容按回车发送（输入 quit 退出）：\n",
           SERVER_IP, SERVER_PORT);

    /* 4. 循环读取键盘输入并收发消息 */
    char send_buf[BUF_SIZE];
    char recv_buf[BUF_SIZE];
    while (fgets(send_buf, sizeof(send_buf), stdin) != NULL) {
        if (strcmp(send_buf, "quit\n") == 0) {
            break;
        }

        size_t len = strlen(send_buf);
        if (send(sock_fd, send_buf, len, 0) < 0) {
            perror("send");
            break;
        }

        ssize_t n = recv(sock_fd, recv_buf, sizeof(recv_buf) - 1, 0);
        if (n > 0) {
            recv_buf[n] = '\0';
            printf("[Client] 收到回复: %s", recv_buf);
        } else if (n == 0) {
            printf("[Client] 服务端已关闭连接\n");
            break;
        } else {
            perror("recv");
            break;
        }
    }

    /* 5. 关闭连接（触发 TCP 四次挥手） */
    close(sock_fd);
    printf("[Client] 已断开连接。\n");
    return EXIT_SUCCESS;
}
```

### 3.3 编译与运行测试

打开两个终端窗口：

```bash
# 编译（建议养成加 -Wall -Wextra 告警选项的好习惯）
gcc -Wall -Wextra tcp_server.c -o tcp_server
gcc -Wall -Wextra tcp_client.c -o tcp_client

# 终端 1：启动服务端
./tcp_server

# 终端 2：启动客户端（也可以直接用 nc 127.0.0.1 8080 测试）
./tcp_client
```

---

## 第四章：新人必踩的 6 大经典坑（避坑手册）

### 坑 1：重启服务端报错 `bind: Address already in use`
- **原因**：上次服务端主动关闭连接后，连接进入 `TIME_WAIT` 状态（持续 `2MSL`，通常 60 秒），系统默认不允许立刻重新绑定同一端口。
- **解法**：在 `bind()` 之前务必加上 `setsockopt(listen_fd, SOL_SOCKET, SO_REUSEADDR, &opt, sizeof(opt))`（上面模板已写好）。

### 坑 2：忘记用 `htons()` 转换端口
- **现象**：服务端写 `server_addr.sin_port = 8080;`，结果客户端死活连不上 8080！
- **原因**：在 x86 小端机上，`8080` (`0x1F90`) 不转换直接当大端解析会变成 `0x901F` = **`36895` 端口**。
- **解法**：永远记住——端口进出 `sockaddr_in` 必须用 `htons()` / `ntohs()`。

### 坑 3：没有正确判断 `recv()` 的三种返回值
`ssize_t n = recv(fd, buf, len, 0);` 必须严格区分 3 种情况：
- `n > 0`：成功读到了 `n` 个字节（注意：TCP 不会自动在末尾加 `'\0'`！）；
- `n == 0`：**对端已关闭连接**，此时必须跳出循环并 `close(fd)`，否则会陷入死循环或泄漏大量 `CLOSE_WAIT`；
- `n < 0`：发生错误，检查 `errno`（若是 `EINTR` 表示被信号打断，可继续重试；非阻塞模式下 `EAGAIN`/`EWOULDBLOCK` 表示当前缓冲区暂无数据）。

### 坑 4：向已断开的连接连续 `send()` 导致程序莫名崩溃退出
- **原因**：对方已经关闭连接后，你再调用 `send()` 写入数据，Linux 内核会向进程发送 **`SIGPIPE`** 信号，而 `SIGPIPE` 的默认动作是**直接杀死你的整个服务器进程**！
- **解法**（任选其一）：
  1. 程序启动时忽略该信号：`signal(SIGPIPE, SIG_IGN);`（推荐）；
  2. 或在 `send()` 时传入 `MSG_NOSIGNAL` 标志：`send(fd, buf, len, MSG_NOSIGNAL)`。

### 坑 5：把 TCP 当成“发一次就收一次完整消息”——粘包与拆包！
- **原因**：TCP 是**字节流**，没有消息边界。客户端连续 `send("hello")`、`send("world")`，服务端一次 `recv()` 可能收到 `"helloworld"`（粘包），也可能先收到 `"hel"` 再收到 `"loworld"`（拆包）。
- **工程标准解法**：**4 字节长度头 + 循环读满 `read_n()` / 写满 `write_n()`**：

```c
/* 确保从 fd 精确读取 n 个字节（处理拆包与信号中断） */
ssize_t read_n(int fd, void *buf, size_t n) {
    size_t left = n;
    char *ptr = (char *)buf;
    while (left > 0) {
        ssize_t ret = recv(fd, ptr, left, 0);
        if (ret < 0) {
            if (errno == EINTR) continue;
            return -1;          // 读取出错
        } else if (ret == 0) {
            return (ssize_t)(n - left);  // 对端提前断开
        }
        left -= (size_t)ret;
        ptr += ret;
    }
    return (ssize_t)n;
}

/* 协议格式：[4字节网络字节序长度 len][len 字节消息体]
 * 发送端：先发 uint32_t net_len = htonl(len)，再发 body
 * 接收端：先 read_n(fd, &net_len, 4)，ntohl 还原出 len，再 read_n(fd, body, len)
 */
```

### 坑 6：单循环服务器同时只能服务 1 个客户端
仔细看第三章的 `tcp_server.c`：当第 1 个客户端连上后，程序会一直停在内层 `while (1)` 的 `recv()` 里陪它聊天；此时第 2 个客户端连进来虽然完成了内核三次握手，却只能排在全连接队列里干等，直到第 1 个客户端退出。

---

## 第五章：下一步进阶路线图

写完并跑通单客户端 Echo 程序后，你的 Linux TCP 编程进阶路线非常清晰：

1. **阶段 1（并发入门）：多进程 / 多线程并发服务器**
   - `accept()` 拿到 `conn_fd` 后，`fork()` 子进程或 `pthread_create()` 新线程去单独服务该客户端，主循环立刻回去 `accept()` 下一位客人。（可结合本目录下的多进程/多线程示例一起练手）
2. **阶段 2（自定义应用协议）：解决粘包/拆包**
   - 用第四章的 `read_n()` / `write_n()` + 4 字节长度头，改造上面的 Echo 程序，实现一个支持“昵称 + 私聊 + 群发”的简易聊天室。
3. **阶段 3（高并发核心）：非阻塞 Socket + `epoll` I/O 多路复用**
   - 当同时在线连接数达到 1 万、10 万（C10K 问题）时，开 1 万个线程会耗尽内存；改用 **单线程/Reactor 线程池 + `epoll`**，让内核主动通知“哪几个 `fd` 有数据可读”，轻松撑起高并发网络服务。

---

## 第六章：新手动手小练习（巩固手感）

1. **练习 1（观察真实握手与挥手）**：开一个新终端运行 `sudo tcpdump -i lo -nn tcp port 8080`，然后启动你的 `tcp_server` 和 `tcp_client` 发一句消息再输入 `quit`，对照抓包输出找出 `[S]`、`[S.]`、`[.]`、`[P.]`、`[F.]`。
2. **练习 2（观察端口状态）**：在客户端连接状态下运行 `ss -antp | grep 8080`，观察 `LISTEN` 和 `ESTABLISHED`；客户端退出瞬间再查一次，看看谁进入了 `TIME_WAIT`。
3. **练习 3（改造升级）**：把 `tcp_server.c` 改成**多线程并发版本**（记得 `pthread_detach()` 防线程资源泄漏，并且把 `conn_fd` 安全传给子线程），同时开 3 个 `tcp_client` 验证能否并发收发！
