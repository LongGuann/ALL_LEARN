/**
 * @file    client_mgr.h
 * @brief   服务端 TCP 客户端连接池管理及协议封包发送接口
 * @details 维护固定上限的连接槽位数组，为每条活跃连接绑定接收环形缓冲区、心跳活跃时间戳及登录会话上下文。
 */

#ifndef __CLIENT_MGR_H__
#define __CLIENT_MGR_H__

#include <stdbool.h>
#include <stdint.h>
#include <time.h>

#include "protocol.h"
#include "ring_buffer.h"

#define MAX_CLIENTS         128          /* MAX_CLIENTS        : 服务端允许并发接入的最大客户端连接数 */
#define CLIENT_RX_BUF_SIZE  (128 * 1024) /* CLIENT_RX_BUF_SIZE : 单连接接收环形缓冲区容量（128KB） */
#define HEARTBEAT_TIMEOUT_S 30           /* HEARTBEAT_TIMEOUT_S: 心跳保活超时阈值（秒），超时无数据则主动断开 */

/**
 * @brief 单个 TCP 客户端连接运行态上下文
 */
typedef struct {
    int           fd;            /* fd          : 客户端 TCP 套接字描述符，-1 表示当前槽位空闲 */
    ring_buffer_t rx_buf;        /* rx_buf      : 专属接收字节流环形缓冲区，用于粘包与半包拆帧 */
    time_t        last_active;   /* last_active : 最近一次收到客户端数据或心跳的 Unix 时间戳（秒） */
    bool          is_logged_in;  /* is_logged_in: 会话鉴权标志，true 表示已完成登录认证 */
    char          peer_ip[16];   /* peer_ip     : TCP 对端 IPv4 地址点分十进制字符串 */
    user_info_t   user;          /* user        : 登录成功后绑定的在线用户资料与 P2P 端点信息 */
} client_conn_t;

/**
 * @brief  初始化客户端连接槽位池，将全部槽位标记为空闲
 */
void client_mgr_init(void);

/**
 * @brief  关闭全部活跃连接并释放环形缓冲区资源，供服务端退出时调用
 */
void client_mgr_destroy(void);

/**
 * @brief  登记一条新接入的客户端连接并分配接收环形缓冲区
 * @param  fd       新接入客户端的 TCP 套接字描述符
 * @param  peer_ip  客户端对端 IPv4 字符串，可为 NULL
 * @return 成功返回已分配的连接上下文指针，连接池已满或分配失败返回 NULL
 */
client_conn_t *client_mgr_add(int fd, const char *peer_ip);

/**
 * @brief  按套接字描述符查找对应的客户端连接上下文
 * @param  fd  客户端 TCP 套接字描述符
 * @return 找到返回连接指针，未找到或 fd 非法返回 NULL
 */
client_conn_t *client_mgr_find_by_fd(int fd);

/**
 * @brief  按已登录账号查找对应的在线客户端连接上下文
 * @param  account  目标用户账号字符串
 * @return 找到返回连接指针，未在线或参数非法返回 NULL
 */
client_conn_t *client_mgr_find_by_account(const char *account);

/**
 * @brief  关闭指定 fd 的连接、销毁其接收缓冲区并归还槽位
 * @param  fd  待移除客户端的 TCP 套接字描述符
 */
void client_mgr_remove(int fd);

/**
 * @brief  活跃连接遍历回调函数原型
 * @param  conn       当前遍历到的活跃连接上下文指针
 * @param  user_data  调用方透传的自定义上下文指针
 * @return 返回 0 继续遍历，返回非 0 立即中止遍历
 */
typedef int (*client_iter_cb)(client_conn_t *conn, void *user_data);

/**
 * @brief  遍历连接池中所有活跃客户端连接并逐一执行回调
 * @param  cb         回调函数指针
 * @param  user_data  透传给回调函数的上下文指针
 */
void client_mgr_foreach(client_iter_cb cb, void *user_data);

/**
 * @brief  统计当前已完成登录鉴权的在线用户总数
 * @return 在线用户数量
 */
int client_mgr_online_count(void);

/**
 * @brief  封装协议包头与 JSON 负载并可靠发送至目标客户端
 * @param  fd         目标客户端 TCP 套接字描述符
 * @param  cmd        协议指令编码（cmd_type_t）
 * @param  json_body  UTF-8 JSON 负载字符串，传入 NULL 或空字符串表示无包体
 * @return 0 发送成功，-1 编码失败或套接字发送异常
 */
int client_send_packet(int fd, uint16_t cmd, const char *json_body);

#endif /* __CLIENT_MGR_H__ */
