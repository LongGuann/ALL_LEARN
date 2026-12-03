/**
 * @file    tcp_client.h
 * @brief   客户端 TCP 长连接与业务协议收发接口声明
 * @details 独立后台线程维护断线自动重连、10 秒应用层心跳保活及基于 RingBuffer 的拆帧，
 *          所有发送接口均为线程安全，接收到的业务帧统一转换为 ui_event_t 投递至 UI 线程。
 */

#ifndef __TCP_CLIENT_H__
#define __TCP_CLIENT_H__

#include <stdbool.h>
#include <stdint.h>

/**
 * @brief  启动客户端 TCP 后台工作线程并连接目标服务端
 * @param  server_ip    服务端 IPv4 地址字符串，为 NULL 或空串时沿用默认值
 * @param  server_port  服务端监听端口（主机字节序），为 0 时默认使用 8888
 * @return 0 表示启动成功或已在运行；-1 表示创建线程失败
 */
int  tcp_client_start(const char *server_ip, uint16_t server_port);

/**
 * @brief  停止 TCP 后台线程、关闭套接字并回收线程资源
 */
void tcp_client_stop(void);

/**
 * @brief  查询当前 TCP 长连接是否处于已连接状态
 * @return true 表示已连接服务端；false 表示未连接或正在重连
 */
bool tcp_client_is_connected(void);

/* =========================================================================
 * 业务请求发送接口（线程安全）
 * ========================================================================= */

/**
 * @brief  发送账号注册请求报文 (CMD_REGISTER_REQ)
 * @param  account   注册账号字符串
 * @param  password  账号密码字符串
 * @param  nickname  用户昵称，为 NULL 时默认回退为 account
 * @param  local_ip  客户端本地 IPv4 地址，为 NULL 时回退为 "127.0.0.1"
 * @param  udp_port  客户端本地 UDP P2P 监听端口（主机字节序）
 * @return 0 表示发送成功；-1 表示未连接或发送失败
 */
int tcp_client_send_register(const char *account, const char *password,
                             const char *nickname, const char *local_ip, uint16_t udp_port);

/**
 * @brief  发送账号登录请求报文 (CMD_LOGIN_REQ)
 * @param  account   登录账号字符串
 * @param  password  登录密码字符串
 * @param  local_ip  客户端本地 IPv4 地址，为 NULL 时回退为 "127.0.0.1"
 * @param  udp_port  客户端本地 UDP P2P 监听端口（主机字节序）
 * @return 0 表示发送成功；-1 表示未连接或发送失败
 */
int tcp_client_send_login(const char *account, const char *password,
                          const char *local_ip, uint16_t udp_port);

/**
 * @brief  请求拉取当前在线用户列表 (CMD_ONLINE_LIST_REQ)
 * @return 0 表示发送成功；-1 表示未连接或发送失败
 */
int tcp_client_send_online_list_req(void);

/**
 * @brief  发送公共聊天室广播消息 (CMD_CHATROOM_MSG)
 * @param  content  消息文本内容
 * @return 0 表示发送成功；-1 表示未连接或发送失败
 */
int tcp_client_send_chatroom_msg(const char *content);

/**
 * @brief  通过服务端中转发送私聊消息 (CMD_PRIVATE_MSG)
 * @param  to_account  目标接收方账号
 * @param  content     消息文本内容
 * @return 0 表示发送成功；-1 表示未连接或发送失败
 */
int tcp_client_send_private_msg(const char *to_account, const char *content);

/**
 * @brief  发送个人资料更新请求 (CMD_PROFILE_UPDATE)
 * @param  signature  新个性签名，为 NULL 时发送空串
 * @param  avatar_id  新头像索引编号
 * @return 0 表示发送成功；-1 表示未连接或发送失败
 */
int tcp_client_send_profile_update(const char *signature, uint8_t avatar_id);

/**
 * @brief  通过服务端代理发送 AI 对话请求 (CMD_AI_CHAT_REQ)
 * @param  prompt  用户提问文本，为 NULL 时发送空串
 * @param  reset   是否清空服务端侧的历史会话上下文
 * @return 0 表示发送成功；-1 表示未连接或发送失败
 */
int tcp_client_send_ai_req(const char *prompt, bool reset);

/**
 * @brief  发送联机棋类对战信令或落子消息 (CMD_GAME_MSG)
 * @param  action      动作类型（如邀请、应答、落子、认输等）
 * @param  to_account  目标对手账号，为 NULL 时默认填 "chatroom"
 * @param  x           棋盘列坐标（非落子动作可填 -1）
 * @param  y           棋盘行坐标（非落子动作可填 -1）
 * @param  stone       棋子阵营标识
 * @return 0 表示发送成功；-1 表示未连接或发送失败
 */
int tcp_client_send_game_msg(const char *action, const char *to_account, int x, int y, int stone);

/**
 * @brief  主动触发断开并重新连接服务端（用于退出登录后重置服务端会话状态）
 */
void tcp_client_reconnect(void);

#endif /* __TCP_CLIENT_H__ */
