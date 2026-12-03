/**
 * @file    udp_peer.c
 * @brief   局域网 UDP 点对点 (P2P) 私聊收发模块实现
 * @details 使用独立后台线程阻塞接收 UDP JSON 报文并投递至 UI 事件队列；
 *          通过设置 1 秒 SO_RCVTIMEO 接收超时确保模块停止时线程可及时退出。
 */

#include "udp_peer.h"

#include <arpa/inet.h>
#include <errno.h>
#include <netinet/in.h>
#include <pthread.h>
#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/socket.h>
#include <sys/time.h>
#include <time.h>
#include <unistd.h>

#include "cJSON.h"
#include "log.h"
#include "ui/ui_manager.h"

/* 模块运行态全局状态变量 */
static int           g_udp_sock   = -1;    /* g_udp_sock: 本地 UDP 监听与发送套接字描述符，未创建时为 -1 */
static uint16_t      g_bound_port = 0;     /* g_bound_port: 实际绑定成功的本地 UDP 端口（主机字节序），未绑定为 0 */
static volatile bool g_running    = false; /* g_running: UDP 接收线程运行标志，停止时置为 false */
static pthread_t     g_tid;                /* g_tid: UDP 后台接收线程句柄 */

/**
 * @brief  从 cJSON 对象中安全读取字符串字段
 * @param  obj  目标 cJSON 对象指针
 * @param  key  待查询字段名（大小写敏感）
 * @param  def  字段缺失或非字符串时的默认返回值
 * @return 字段对应的字符串指针或默认值 def
 */
static const char *j_str(const cJSON *obj, const char *key, const char *def)
{
    const cJSON *it = cJSON_GetObjectItemCaseSensitive(obj, key);
    return (cJSON_IsString(it) && it->valuestring) ? it->valuestring : def;
}

/**
 * @brief  通过内核路由查询获取访问服务端所使用的本机出口网卡 IPv4 地址
 * @param  server_ip  目标服务端 IPv4 地址字符串
 * @param  out_ip     输出本机 IPv4 字符串的缓冲区
 * @param  out_size   out_ip 缓冲区容量（字节）
 */
void udp_peer_get_local_ip(const char *server_ip, char *out_ip, size_t out_size)
{
    snprintf(out_ip, out_size, "127.0.0.1");
    if (!server_ip || strcmp(server_ip, "127.0.0.1") == 0) {
        return;
    }

    int s = socket(AF_INET, SOCK_DGRAM, 0);
    if (s < 0) return;

    /* 对 UDP 套接字调用 connect() 不会发出网络包，仅触发内核选路以绑定本地出口地址 */
    struct sockaddr_in dst; /* dst: 用于触发内核路由选择的远端服务端地址 */
    memset(&dst, 0, sizeof(dst));
    dst.sin_family = AF_INET;
    dst.sin_port   = htons(8888);
    if (inet_pton(AF_INET, server_ip, &dst.sin_addr) == 1 &&
        connect(s, (struct sockaddr *)&dst, sizeof(dst)) == 0) {
        struct sockaddr_in local; /* local: getsockname() 返回的本地出口地址信息 */
        socklen_t len = sizeof(local);
        if (getsockname(s, (struct sockaddr *)&local, &len) == 0) {
            inet_ntop(AF_INET, &local.sin_addr, out_ip, (socklen_t)out_size);
        }
    }
    close(s);
}

/**
 * @brief  UDP P2P 后台接收线程入口函数，循环解包 JSON 私聊消息并投递至 UI 队列
 * @param  arg  未使用线程参数
 * @return 恒返回 NULL
 */
static void *udp_recv_thread(void *arg)
{
    (void)arg;
    LOG_I("[UDP P2P] 接收线程已启动 (port=%u)", g_bound_port);

    char buf[4096]; /* buf: 单次 UDP 数据报接收缓冲区（末尾预留 1 字节存 '\0'） */
    while (g_running) {
        struct sockaddr_in from_addr; /* from_addr: 发送方网络地址信息 */
        socklen_t from_len = sizeof(from_addr);
        ssize_t n = recvfrom(g_udp_sock, buf, sizeof(buf) - 1, 0,
                             (struct sockaddr *)&from_addr, &from_len);
        if (n < 0) {
            if (errno == EAGAIN || errno == EWOULDBLOCK || errno == EINTR) {
                /* 套接字配置了 1 秒接收超时，超时唤醒后继续检查 g_running 实现优雅退出 */
                continue;
            }
            if (g_running) {
                LOG_W("[UDP P2P] recvfrom 出错: %s", strerror(errno));
            }
            continue;
        }
        if (n == 0) {
            continue;
        }

        buf[n] = '\0';
        cJSON *root = cJSON_Parse(buf);
        if (!root) {
            LOG_W("[UDP P2P] 忽略非 JSON 数据包 (%zd 字节)", n);
            continue;
        }

        const char *from = j_str(root, "from", "");      /* from: 发送方账号 */
        const char *nick = j_str(root, "nickname", from); /* nick: 发送方昵称 */
        const char *text = j_str(root, "content", "");    /* text: 私聊正文 */

        if (from[0] != '\0' && text[0] != '\0') {
            char peer_ip[16] = {0}; /* peer_ip: 发送方点分十进制 IPv4 地址 */
            inet_ntop(AF_INET, &from_addr.sin_addr, peer_ip, sizeof(peer_ip));
            LOG_I("[UDP P2P] 收到 %s(%s) @%s:%u 私聊: %s",
                  nick, from, peer_ip, ntohs(from_addr.sin_port), text);

            ui_event_t ev; /* ev: 投递给 UI 主线程的私聊事件结构体 */
            memset(&ev, 0, sizeof(ev));
            ev.type = UI_EVT_CHAT_MSG;
            ev.ok   = true;
            snprintf(ev.channel, sizeof(ev.channel), "%s", from);
            snprintf(ev.from, sizeof(ev.from), "%s", from);
            snprintf(ev.nickname, sizeof(ev.nickname), "%s", nick);
            snprintf(ev.text, sizeof(ev.text), "%s", text);
            ui_post_event(&ev);
        }

        cJSON_Delete(root);
    }

    LOG_I("[UDP P2P] 接收线程已安全退出");
    return NULL;
}

/**
 * @brief  向指定对端 IP:Port 直连发送 JSON 格式 UDP 私聊消息
 * @param  peer_ip        对端 IPv4 地址字符串
 * @param  peer_port      对端 UDP 监听端口（主机字节序）
 * @param  from_account   发送方账号
 * @param  from_nickname  发送方昵称，为空时回退使用 from_account
 * @param  content        私聊消息正文
 * @return 0 表示发送成功；-1 表示参数非法、JSON 构造失败或 sendto 失败
 */
int udp_peer_send_msg(const char *peer_ip, uint16_t peer_port,
                      const char *from_account, const char *from_nickname,
                      const char *content)
{
    if (g_udp_sock < 0 || !peer_ip || peer_ip[0] == '\0' || peer_port == 0 ||
        !from_account || from_account[0] == '\0' || !content || content[0] == '\0') {
        return -1;
    }

    struct sockaddr_in dst; /* dst: 目标对端 UDP 套接字地址 */
    memset(&dst, 0, sizeof(dst));
    dst.sin_family = AF_INET;
    dst.sin_port   = htons(peer_port);
    if (inet_pton(AF_INET, peer_ip, &dst.sin_addr) != 1) {
        LOG_W("[UDP P2P] 非法对端 IP: %s", peer_ip);
        return -1;
    }

    cJSON *j = cJSON_CreateObject();
    if (!j) {
        return -1;
    }
    cJSON_AddStringToObject(j, "from", from_account);
    cJSON_AddStringToObject(j, "nickname",
                            (from_nickname && from_nickname[0]) ? from_nickname : from_account);
    cJSON_AddStringToObject(j, "content", content);
    cJSON_AddNumberToObject(j, "timestamp", (double)time(NULL));

    char *json_str = cJSON_PrintUnformatted(j); /* json_str: 序列化后的紧凑 JSON 报文 */
    cJSON_Delete(j);
    if (!json_str) {
        return -1;
    }

    ssize_t sent = sendto(g_udp_sock, json_str, strlen(json_str), 0,
                          (struct sockaddr *)&dst, sizeof(dst));
    free(json_str);

    if (sent <= 0) {
        LOG_W("[UDP P2P] sendto %s:%u 失败: %s", peer_ip, peer_port, strerror(errno));
        return -1;
    }

    LOG_I("[UDP P2P] 直连发送 -> %s:%u: %s", peer_ip, peer_port, content);
    return 0;
}

/**
 * @brief  创建 UDP 套接字、顺序探测绑定本地端口并启动后台接收线程
 * @param  preferred_port  优先尝试绑定的本地端口号（主机字节序），0 表示默认从 9001 开始
 * @return 0 表示启动成功或已在运行；-1 表示套接字创建、端口绑定或线程创建失败
 */
int udp_peer_start(uint16_t preferred_port)
{
    if (g_running) return 0;

    g_udp_sock = socket(AF_INET, SOCK_DGRAM, 0);
    if (g_udp_sock < 0) {
        LOG_E("[UDP P2P] 创建 UDP Socket 失败: %s", strerror(errno));
        return -1;
    }

    /* 配置 1 秒 SO_RCVTIMEO，避免模块停止时 recvfrom() 永久阻塞 */
    struct timeval tv = { .tv_sec = 1, .tv_usec = 0 };
    setsockopt(g_udp_sock, SOL_SOCKET, SO_RCVTIMEO, &tv, sizeof(tv));

    uint16_t base_port = preferred_port ? preferred_port : 9001; /* base_port: 端口顺延探测起始值 */
    bool bound = false;                                          /* bound: 是否成功绑定本地端口标志 */
    for (uint16_t offset = 0; offset < 20; offset++) {
        uint16_t try_port = (uint16_t)(base_port + offset);
        struct sockaddr_in addr;
        memset(&addr, 0, sizeof(addr));
        addr.sin_family      = AF_INET;
        addr.sin_addr.s_addr = htonl(INADDR_ANY);
        addr.sin_port        = htons(try_port);

        if (bind(g_udp_sock, (struct sockaddr *)&addr, sizeof(addr)) == 0) {
            g_bound_port = try_port;
            bound = true;
            break;
        }
    }

    if (!bound) {
        LOG_E("[UDP P2P] 连续尝试 20 个端口均绑定失败");
        close(g_udp_sock);
        g_udp_sock = -1;
        return -1;
    }

    g_running = true;
    if (pthread_create(&g_tid, NULL, udp_recv_thread, NULL) != 0) {
        g_running = false;
        close(g_udp_sock);
        g_udp_sock = -1;
        return -1;
    }

    LOG_I("[UDP P2P] 本地监听就绪: 0.0.0.0:%u", g_bound_port);
    return 0;
}

/**
 * @brief  停止 UDP P2P 后台接收线程并释放本地套接字描述符
 */
void udp_peer_stop(void)
{
    if (!g_running) return;
    g_running = false;
    pthread_join(g_tid, NULL);
    if (g_udp_sock >= 0) {
        close(g_udp_sock);
        g_udp_sock = -1;
    }
}

/**
 * @brief  返回当前已绑定的本地 UDP 端口号
 * @return 主机字节序端口号；未绑定时为 0
 */
uint16_t udp_peer_get_port(void)
{
    return g_bound_port;
}
