/*
 * Phase 2 命令行联调客户端 (CLI Test Client)
 *
 * 用法：
 *   ./build/cli_client [server_ip] [port] [local_udp_port]
 *   示例：./build/cli_client 127.0.0.1 8888 9001
 *
 * 支持交互指令：
 *   reg  <account> <password> <nickname>   注册新账号
 *   login <account> <password>             登录鉴权 (验证 ACK=1/0)
 *   list                                   手动拉取在线好友列表
 *   chat <message>                         在公共聊天室群发消息
 *   pm   <target_account> <message>        TCP 私聊指定在线好友
 *   sig  <new_signature> <avatar_id>       修改个性签名与头像
 *   quit                                   退出客户端
 */

#include <arpa/inet.h>
#include <errno.h>
#include <netinet/in.h>
#include <pthread.h>
#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/socket.h>
#include <unistd.h>

#include "cJSON.h"
#include "protocol.h"
#include "ring_buffer.h"

static int g_sock = -1;
static volatile bool g_running = true;
static uint16_t g_udp_port = 9001;

static int send_all(int fd, const uint8_t *buf, size_t len)
{
    size_t sent = 0;
    while (sent < len) {
        ssize_t n = send(fd, buf + sent, len - sent, MSG_NOSIGNAL);
        if (n > 0) {
            sent += (size_t)n;
        } else if (n < 0 && errno == EINTR) {
            continue;
        } else {
            return -1;
        }
    }
    return 0;
}

static int send_packet(uint16_t cmd, const char *json_body)
{
    uint32_t body_len = json_body ? (uint32_t)strlen(json_body) : 0;
    pkg_header_t hdr;
    if (pkg_header_encode(&hdr, cmd, body_len) != 0) {
        return -1;
    }
    if (send_all(g_sock, (const uint8_t *)&hdr, PKG_HEADER_SIZE) != 0) {
        return -1;
    }
    if (body_len > 0 && send_all(g_sock, (const uint8_t *)json_body, body_len) != 0) {
        return -1;
    }
    return 0;
}

static void print_frame(uint16_t cmd, const char *body)
{
    if (cmd == CMD_HEARTBEAT) {
        return; /* 心跳静默，避免刷屏干扰输入 */
    }
    const char *name = "UNKNOWN";
    switch (cmd) {
        case CMD_REGISTER_ACK:    name = "REGISTER_ACK";    break;
        case CMD_LOGIN_ACK:       name = "LOGIN_ACK";       break;
        case CMD_ONLINE_LIST_RSP: name = "ONLINE_LIST";     break;
        case CMD_CHATROOM_MSG:    name = "CHATROOM_MSG";    break;
        case CMD_PRIVATE_MSG:     name = "PRIVATE_MSG";     break;
        default: break;
    }
    printf("\n\033[36m<<< [%s (0x%02X)]\033[0m %s\n> ", name, cmd, body);
    fflush(stdout);
}

/* 后台接收线程：使用 RingBuffer 拆出服务端推送的每一帧 */
static void *recv_thread_fn(void *arg)
{
    (void)arg;
    ring_buffer_t rb;
    rb_init(&rb, 64 * 1024);

    uint8_t tmp[4096];
    char body[PKG_MAX_BODY_LEN + 1];

    while (g_running) {
        ssize_t n = recv(g_sock, tmp, sizeof(tmp), 0);
        if (n <= 0) {
            if (g_running) {
                printf("\n\033[31m[断开] 与服务端连接已关闭\033[0m\n");
            }
            g_running = false;
            break;
        }

        rb_write(&rb, tmp, (size_t)n);
        while (rb_readable(&rb) >= PKG_HEADER_SIZE) {
            pkg_header_t raw_hdr;
            rb_peek(&rb, &raw_hdr, PKG_HEADER_SIZE);

            uint16_t cmd = 0;
            uint32_t body_len = 0;
            if (pkg_header_decode(&raw_hdr, &cmd, &body_len) != 0) {
                rb_consume(&rb, 1);
                continue;
            }
            if (rb_readable(&rb) < PKG_HEADER_SIZE + body_len) {
                break;
            }
            rb_consume(&rb, PKG_HEADER_SIZE);
            if (body_len > 0) {
                rb_read(&rb, body, body_len);
            }
            body[body_len] = '\0';
            print_frame(cmd, body);
        }
    }

    rb_destroy(&rb);
    return NULL;
}

/* 后台心跳线程：每 10 秒发送一次 CMD_HEARTBEAT */
static void *heartbeat_thread_fn(void *arg)
{
    (void)arg;
    int ticks = 0;
    while (g_running) {
        sleep(1);
        ticks++;
        if (ticks >= 10) {
            ticks = 0;
            send_packet(CMD_HEARTBEAT, NULL);
        }
    }
    return NULL;
}

static void print_help(void)
{
    printf("可用命令:\n");
    printf("  reg   <account> <password> <nickname>  注册新账号\n");
    printf("  login <account> <password>             登录账号\n");
    printf("  list                                   拉取在线好友列表\n");
    printf("  chat  <内容>                           发送公共聊天室消息\n");
    printf("  pm    <对方账号> <内容>                TCP 私聊\n");
    printf("  sig   <新签名> <头像ID(0-7)>           修改签名与头像\n");
    printf("  quit                                   退出\n");
}

int main(int argc, char *argv[])
{
    const char *server_ip = (argc >= 2) ? argv[1] : "127.0.0.1";
    uint16_t port         = (argc >= 3) ? (uint16_t)atoi(argv[2]) : 8888;
    g_udp_port            = (argc >= 4) ? (uint16_t)atoi(argv[3]) : 9001;

    g_sock = socket(AF_INET, SOCK_STREAM, 0);
    if (g_sock < 0) {
        perror("socket");
        return 1;
    }

    struct sockaddr_in srv;
    memset(&srv, 0, sizeof(srv));
    srv.sin_family = AF_INET;
    srv.sin_port   = htons(port);
    inet_pton(AF_INET, server_ip, &srv.sin_addr);

    if (connect(g_sock, (struct sockaddr *)&srv, sizeof(srv)) < 0) {
        perror("connect");
        close(g_sock);
        return 1;
    }

    printf("\033[32m已连接到服务端 %s:%u (本地上报 UDP 端口=%u)\033[0m\n",
           server_ip, port, g_udp_port);
    print_help();

    pthread_t tid_rx, tid_hb;
    pthread_create(&tid_rx, NULL, recv_thread_fn, NULL);
    pthread_create(&tid_hb, NULL, heartbeat_thread_fn, NULL);

    char line[1024];
    while (g_running) {
        printf("> ");
        fflush(stdout);
        if (!fgets(line, sizeof(line), stdin)) {
            break;
        }
        line[strcspn(line, "\r\n")] = '\0';
        if (line[0] == '\0') {
            continue;
        }

        if (strcmp(line, "quit") == 0 || strcmp(line, "exit") == 0) {
            break;
        } else if (strcmp(line, "help") == 0) {
            print_help();
        } else if (strcmp(line, "list") == 0) {
            send_packet(CMD_ONLINE_LIST_REQ, NULL);
        } else if (strncmp(line, "reg ", 4) == 0) {
            char acc[32] = {0}, pwd[32] = {0}, nick[32] = {0};
            if (sscanf(line + 4, "%31s %31s %31s", acc, pwd, nick) >= 2) {
                cJSON *j = cJSON_CreateObject();
                cJSON_AddStringToObject(j, "account", acc);
                cJSON_AddStringToObject(j, "password", pwd);
                cJSON_AddStringToObject(j, "nickname", nick[0] ? nick : acc);
                cJSON_AddStringToObject(j, "ip", "127.0.0.1");
                cJSON_AddNumberToObject(j, "udp_port", g_udp_port);
                char *s = cJSON_PrintUnformatted(j);
                send_packet(CMD_REGISTER_REQ, s);
                free(s);
                cJSON_Delete(j);
            } else {
                printf("用法: reg <account> <password> [nickname]\n");
            }
        } else if (strncmp(line, "login ", 6) == 0) {
            char acc[32] = {0}, pwd[32] = {0};
            if (sscanf(line + 6, "%31s %31s", acc, pwd) == 2) {
                cJSON *j = cJSON_CreateObject();
                cJSON_AddStringToObject(j, "account", acc);
                cJSON_AddStringToObject(j, "password", pwd);
                cJSON_AddStringToObject(j, "ip", "127.0.0.1");
                cJSON_AddNumberToObject(j, "udp_port", g_udp_port);
                char *s = cJSON_PrintUnformatted(j);
                send_packet(CMD_LOGIN_REQ, s);
                free(s);
                cJSON_Delete(j);
            } else {
                printf("用法: login <account> <password>\n");
            }
        } else if (strncmp(line, "chat ", 5) == 0) {
            cJSON *j = cJSON_CreateObject();
            cJSON_AddStringToObject(j, "content", line + 5);
            char *s = cJSON_PrintUnformatted(j);
            send_packet(CMD_CHATROOM_MSG, s);
            free(s);
            cJSON_Delete(j);
        } else if (strncmp(line, "pm ", 3) == 0) {
            char target[32] = {0};
            const char *p = line + 3;
            if (sscanf(p, "%31s", target) == 1) {
                const char *msg = strchr(p, ' ');
                if (msg && msg[1] != '\0') {
                    cJSON *j = cJSON_CreateObject();
                    cJSON_AddStringToObject(j, "to", target);
                    cJSON_AddStringToObject(j, "content", msg + 1);
                    char *s = cJSON_PrintUnformatted(j);
                    send_packet(CMD_PRIVATE_MSG, s);
                    free(s);
                    cJSON_Delete(j);
                }
            }
        } else if (strncmp(line, "sig ", 4) == 0) {
            char sig[64] = {0};
            int ava = 0;
            if (sscanf(line + 4, "%63s %d", sig, &ava) == 2) {
                cJSON *j = cJSON_CreateObject();
                cJSON_AddStringToObject(j, "signature", sig);
                cJSON_AddNumberToObject(j, "avatar_id", ava);
                char *s = cJSON_PrintUnformatted(j);
                send_packet(CMD_PROFILE_UPDATE, s);
                free(s);
                cJSON_Delete(j);
            } else {
                printf("用法: sig <新签名(无空格)> <头像ID>\n");
            }
        } else {
            printf("未知命令，输入 help 查看用法。\n");
        }
    }

    g_running = false;
    shutdown(g_sock, SHUT_RDWR);
    close(g_sock);
    pthread_join(tid_rx, NULL);
    pthread_cancel(tid_hb);
    pthread_join(tid_hb, NULL);
    return 0;
}
