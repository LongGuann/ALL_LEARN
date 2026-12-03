/**
 * @file    handler.h
 * @brief   服务端应用层协议业务分发与广播接口定义
 * @details 承接 epoll 主循环解包后的完整协议帧，路由至注册、登录、聊天、资料更新、AI 代理及棋类信令处理逻辑。
 */

#ifndef __HANDLER_H__
#define __HANDLER_H__

#include <stdint.h>

#include "client_mgr.h"

/**
 * @brief  分发单个已解码的完整协议帧到对应业务处理器
 * @param  conn       发送该协议帧的客户端连接上下文指针
 * @param  cmd        主机字节序协议指令码（cmd_type_t）
 * @param  json_body  以 '\0' 结尾的 JSON 负载字符串，允许为空串或 NULL
 */
void handler_dispatch(client_conn_t *conn, uint16_t cmd, const char *json_body);

/**
 * @brief  汇总全部已登录用户信息并向所有在线客户端广播在线列表（CMD_ONLINE_LIST_RSP）
 */
void handler_broadcast_online_list(void);

#endif /* __HANDLER_H__ */
