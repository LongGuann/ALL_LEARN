/**
 * @file    udp_peer.h
 * @brief   局域网 UDP 点对点 (P2P) 私聊通信接口声明
 * @details 客户端启动时绑定本地 UDP 端口并随登录上报，私聊消息优先通过 UDP 直连对端 IP:Port，
 *          避免经由中心服务端转发；端口冲突时自动顺延绑定以支持同机多实例部署。
 */

#ifndef __UDP_PEER_H__
#define __UDP_PEER_H__

#include <stddef.h>
#include <stdint.h>

/**
 * @brief  绑定本地 UDP 端口并启动后台接收线程
 * @param  preferred_port  期望绑定的起始端口（主机字节序），为 0 时默认从 9001 开始尝试
 * @return 0 表示监听就绪；-1 表示创建套接字、连续端口绑定或线程创建失败
 */
int      udp_peer_start(uint16_t preferred_port);

/**
 * @brief  停止 UDP 后台接收线程并关闭本地套接字
 */
void     udp_peer_stop(void);

/**
 * @brief  获取当前实际成功绑定的本地 UDP 端口号
 * @return 已绑定的端口号（主机字节序）；未启动时返回 0
 */
uint16_t udp_peer_get_port(void);

/**
 * @brief  探测本机访问指定服务端所使用的出口网卡 IPv4 地址
 * @param  server_ip  目标服务端 IPv4 地址字符串
 * @param  out_ip     输出本机 IPv4 字符串缓冲区（探测失败时回退为 "127.0.0.1"）
 * @param  out_size   out_ip 缓冲区容量（字节）
 */
void udp_peer_get_local_ip(const char *server_ip, char *out_ip, size_t out_size);

/**
 * @brief  通过 UDP 直连向指定对端发送一条 JSON 格式私聊报文
 * @param  peer_ip        目标对端 IPv4 地址字符串
 * @param  peer_port      目标对端 UDP 监听端口（主机字节序）
 * @param  from_account   发送方账号
 * @param  from_nickname  发送方昵称，为空时回退为 from_account
 * @param  content        私聊消息正文
 * @return 0 表示发送成功；-1 表示参数非法或发送失败（调用方可降级走 TCP 中转）
 */
int udp_peer_send_msg(const char *peer_ip, uint16_t peer_port,
                      const char *from_account, const char *from_nickname,
                      const char *content);

#endif /* __UDP_PEER_H__ */
