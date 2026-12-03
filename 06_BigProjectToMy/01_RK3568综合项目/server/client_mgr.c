/**
 * @file    client_mgr.c
 * @brief   服务端 TCP 客户端连接池管理与可靠封包发送实现
 * @details 基于固定容量静态连接表管理在线会话生命周期，发送层循环处理部分写入、EINTR 与 EAGAIN。
 */

#include "client_mgr.h"

#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/socket.h>
#include <unistd.h>

#include "log.h"

/* g_clients: 服务端静态客户端连接槽位池，槽位 fd == -1 表示空闲 */
static client_conn_t g_clients[MAX_CLIENTS];

/**
 * @brief  初始化客户端连接槽位池并将所有槽位 fd 置为 -1
 */
void client_mgr_init(void)
{
    memset(g_clients, 0, sizeof(g_clients));
    for (int i = 0; i < MAX_CLIENTS; i++) {
        g_clients[i].fd = -1;
    }
}

/**
 * @brief  关闭全部活跃客户端套接字并释放其接收环形缓冲区
 */
void client_mgr_destroy(void)
{
    for (int i = 0; i < MAX_CLIENTS; i++) {
        if (g_clients[i].fd >= 0) {
            close(g_clients[i].fd);
            rb_destroy(&g_clients[i].rx_buf);
            g_clients[i].fd = -1;
        }
    }
}

/**
 * @brief  在连接池中分配空闲槽位，初始化新客户端连接上下文与接收缓冲区
 * @param  fd       客户端 TCP 套接字描述符
 * @param  peer_ip  客户端对端 IPv4 字符串，可为 NULL
 * @return 成功返回新连接上下文指针，无空闲槽位或缓冲区初始化失败返回 NULL
 */
client_conn_t *client_mgr_add(int fd, const char *peer_ip)
{
    for (int i = 0; i < MAX_CLIENTS; i++) {
        if (g_clients[i].fd < 0) {
            client_conn_t *c = &g_clients[i]; /* c: 选中的空闲客户端连接槽位指针 */
            memset(c, 0, sizeof(*c));
            if (rb_init(&c->rx_buf, CLIENT_RX_BUF_SIZE) != 0) {
                LOG_E("为 fd=%d 分配 RingBuffer 失败", fd);
                return NULL;
            }
            c->fd           = fd;
            c->last_active  = time(NULL);
            c->is_logged_in = false;
            if (peer_ip) {
                snprintf(c->peer_ip, sizeof(c->peer_ip), "%s", peer_ip);
            }
            return c;
        }
    }
    LOG_W("连接数已达上限 (%d)，拒绝 fd=%d", MAX_CLIENTS, fd);
    return NULL;
}

/**
 * @brief  根据 TCP 套接字描述符线性查找对应的客户端连接
 * @param  fd  目标客户端套接字描述符
 * @return 找到返回连接指针，未找到或 fd < 0 返回 NULL
 */
client_conn_t *client_mgr_find_by_fd(int fd)
{
    if (fd < 0) {
        return NULL;
    }
    for (int i = 0; i < MAX_CLIENTS; i++) {
        if (g_clients[i].fd == fd) {
            return &g_clients[i];
        }
    }
    return NULL;
}

/**
 * @brief  根据已登录用户账号查找活跃连接，用于防重复登录与定向消息转发
 * @param  account  待查找的用户账号字符串
 * @return 找到返回对应在线连接指针，未找到或参数无效返回 NULL
 */
client_conn_t *client_mgr_find_by_account(const char *account)
{
    if (!account || account[0] == '\0') {
        return NULL;
    }
    for (int i = 0; i < MAX_CLIENTS; i++) {
        if (g_clients[i].fd >= 0 && g_clients[i].is_logged_in &&
            strncmp(g_clients[i].user.account, account, sizeof(g_clients[i].user.account)) == 0) {
            return &g_clients[i];
        }
    }
    return NULL;
}

/**
 * @brief  关闭指定客户端连接、释放接收环形缓冲区并重置槽位为空闲
 * @param  fd  待清理客户端的套接字描述符
 */
void client_mgr_remove(int fd)
{
    client_conn_t *c = client_mgr_find_by_fd(fd);
    if (!c) {
        return;
    }
    close(c->fd);
    rb_destroy(&c->rx_buf);
    memset(c, 0, sizeof(*c));
    c->fd = -1;
}

/**
 * @brief  遍历全部活跃连接并调用回调，支持回调返回非 0 提前终止
 * @param  cb         客户端遍历回调函数
 * @param  user_data  透传给回调函数的自定义上下文指针
 */
void client_mgr_foreach(client_iter_cb cb, void *user_data)
{
    if (!cb) {
        return;
    }
    for (int i = 0; i < MAX_CLIENTS; i++) {
        if (g_clients[i].fd >= 0) {
            if (cb(&g_clients[i], user_data) != 0) {
                break;
            }
        }
    }
}

/**
 * @brief  统计当前连接池中已完成登录认证的在线客户端数量
 * @return 已登录在线用户数
 */
int client_mgr_online_count(void)
{
    int count = 0; /* count: 已登录活跃连接计数器 */
    for (int i = 0; i < MAX_CLIENTS; i++) {
        if (g_clients[i].fd >= 0 && g_clients[i].is_logged_in) {
            count++;
        }
    }
    return count;
}

/**
 * @brief  循环发送完整字节缓冲区，兼容短写、信号中断及非阻塞发送缓冲暂满
 * @param  fd   目标客户端 TCP 套接字描述符
 * @param  buf  待发送字节数据起始指针
 * @param  len  待发送字节总长度
 * @return 0 全部发送完成，-1 发生不可恢复发送错误
 */
static int send_all(int fd, const uint8_t *buf, size_t len)
{
    size_t sent = 0; /* sent: 累计已成功写入内核发送缓冲区的字节数 */
    while (sent < len) {
        /* 使用 MSG_NOSIGNAL 避免对端意外断开时触发 SIGPIPE 终止进程 */
        ssize_t n = send(fd, buf + sent, len - sent, MSG_NOSIGNAL); /* n: 单次 send 返回字节数或错误码 */
        if (n > 0) {
            sent += (size_t)n;
        } else if (n < 0 && errno == EINTR) {
            continue;
        } else if (n < 0 && (errno == EAGAIN || errno == EWOULDBLOCK)) {
            /* 非阻塞套接字发送缓冲区暂满时短暂退避 1ms 等待内核排空 */
            usleep(1000);
            continue;
        } else {
            return -1;
        }
    }
    return 0;
}

/**
 * @brief  将协议指令与 JSON 负载编码为标准协议帧并发送至指定客户端
 * @param  fd         目标客户端 TCP 套接字描述符
 * @param  cmd        协议指令码（cmd_type_t）
 * @param  json_body  JSON 字符串负载，传 NULL 表示空负载帧
 * @return 0 发送成功，-1 包头编码失败或底层发送失败
 */
int client_send_packet(int fd, uint16_t cmd, const char *json_body)
{
    uint32_t body_len = json_body ? (uint32_t)strlen(json_body) : 0; /* body_len: JSON 负载有效字节数 */
    pkg_header_t hdr;                                                /* hdr: 网络字节序 12 字节协议包头 */
    if (pkg_header_encode(&hdr, cmd, body_len) != 0) {
        LOG_E("包头编码失败: cmd=0x%02X, body_len=%u", cmd, body_len);
        return -1;
    }

    if (send_all(fd, (const uint8_t *)&hdr, PKG_HEADER_SIZE) != 0) {
        return -1;
    }
    if (body_len > 0) {
        if (send_all(fd, (const uint8_t *)json_body, body_len) != 0) {
            return -1;
        }
    }
    return 0;
}
