/**
 * @file    protocol.h
 * @brief   客户端与服务端通用应用层二进制通信协议定义
 * @details 采用 12 字节定长大端包头 + 变长 UTF-8 JSON 负载帧格式，配合编解码内联函数统一校验魔数与负载上限。
 */

#ifndef __PROTOCOL_H__
#define __PROTOCOL_H__

#include <stdint.h>
#include <stddef.h>
#include <arpa/inet.h>

/*
 * 协议帧格式（网络字节序 / 大端）：
 * +------------+------------+------------+------------+-------------------+
 * | magic (4B) |  cmd (2B)  | rsvd (2B)  | body_len(4)|  JSON body (N B)  |
 * +------------+------------+------------+------------+-------------------+
 *  0xAA55AA55    cmd_type_t     0x0000      0 ~ 64KB     UTF-8 JSON string
 */

#define PKG_MAGIC           0xAA55AA55U     /* PKG_MAGIC: 协议帧头固定同步魔数 */
#define PKG_MAX_BODY_LEN    (64U * 1024U)   /* PKG_MAX_BODY_LEN: 单帧允许的最大负载字节数（64KB），防止畸形包耗尽内存 */

/**
 * @brief 应用层协议指令类型枚举
 */
typedef enum {
    CMD_REGISTER_REQ    = 0x01, /* CMD_REGISTER_REQ   : 注册请求，负载含 {account, password, nickname, ip, udp_port} */
    CMD_REGISTER_ACK    = 0x02, /* CMD_REGISTER_ACK   : 注册应答，负载含 {ack: 1/0, msg} */
    CMD_LOGIN_REQ       = 0x03, /* CMD_LOGIN_REQ      : 登录请求，负载含 {account, password, ip, udp_port} */
    CMD_LOGIN_ACK       = 0x04, /* CMD_LOGIN_ACK      : 登录应答，负载含 {ack: 1/0, msg, user_info} */
    CMD_ONLINE_LIST_REQ = 0x05, /* CMD_ONLINE_LIST_REQ: 客户端主动拉取在线用户列表 */
    CMD_ONLINE_LIST_RSP = 0x06, /* CMD_ONLINE_LIST_RSP: 在线用户列表应答及上下线全员广播，负载含 {users: [...]} */
    CMD_CHATROOM_MSG    = 0x07, /* CMD_CHATROOM_MSG   : 聊天室群聊消息，负载含 {from, nickname, content, timestamp} */
    CMD_PRIVATE_MSG     = 0x08, /* CMD_PRIVATE_MSG    : TCP 通道私聊转发消息，负载含 {from, to, content, timestamp} */
    CMD_PROFILE_UPDATE  = 0x09, /* CMD_PROFILE_UPDATE : 用户资料更新请求，负载含 {signature, avatar_id} */
    CMD_HEARTBEAT       = 0x0A, /* CMD_HEARTBEAT      : 保活心跳帧（客户端周期发送，服务端超时剔除） */
    CMD_AI_CHAT_REQ     = 0x0B, /* CMD_AI_CHAT_REQ    : 服务端 AI 代理提问请求，负载含 {prompt, reset} */
    CMD_AI_CHAT_RSP     = 0x0C, /* CMD_AI_CHAT_RSP    : 服务端 AI 代理回复应答，负载含 {ok: 1/0, reply} */
    CMD_GAME_MSG        = 0x0D  /* CMD_GAME_MSG       : 联网五子棋对战信令，负载含 {action, to, from, nickname, x, y, stone} */
} cmd_type_t;

/**
 * @brief 12 字节定长二进制协议包头（紧凑对齐，字段按网络字节序存储）
 */
typedef struct {
    uint32_t magic;    /* magic   : 帧同步魔数，固定为 htonl(PKG_MAGIC) */
    uint16_t cmd;      /* cmd     : 指令编码，取值见 cmd_type_t（网络字节序） */
    uint16_t reserved; /* reserved: 对齐保留字段，固定填充 0 */
    uint32_t body_len; /* body_len: 后续 JSON 负载字节数，范围 [0, PKG_MAX_BODY_LEN]（网络字节序） */
} __attribute__((packed)) pkg_header_t;

/* 编译期尺寸断言：防止结构体对齐填充破坏线缆协议布局 */
_Static_assert(sizeof(pkg_header_t) == 12, "pkg_header_t must be exactly 12 bytes");

#define PKG_HEADER_SIZE     (sizeof(pkg_header_t)) /* PKG_HEADER_SIZE: 协议包头固定长度（12 字节） */

/**
 * @brief 运行时在线用户信息描述结构体
 */
typedef struct {
    char     account[32];   /* account  : 用户唯一登录账号（以 '\0' 结尾） */
    char     nickname[32];  /* nickname : 用户显示昵称 */
    char     ip[16];        /* ip       : 用户端 IPv4 地址点分十进制字符串 */
    uint16_t udp_port;      /* udp_port : 用户端 P2P UDP 监听端口号（主机字节序） */
    char     signature[64]; /* signature: 用户个性签名文本 */
    uint8_t  avatar_id;     /* avatar_id: 预设头像索引编号（0 ~ 7） */
    uint8_t  is_online;     /* is_online: 在线状态标志（1 在线，0 离线） */
} user_info_t;

/**
 * @brief  将主机字节序的指令号与负载长度编码为网络字节序协议包头
 * @param  out      输出包头结构体指针
 * @param  cmd      主机字节序协议指令码
 * @param  body_len 负载长度（字节），不得超过 PKG_MAX_BODY_LEN
 * @return 0 编码成功，-1 参数空指针或长度超限
 */
static inline int pkg_header_encode(pkg_header_t *out, uint16_t cmd, uint32_t body_len)
{
    if (!out || body_len > PKG_MAX_BODY_LEN) {
        return -1;
    }
    out->magic    = htonl(PKG_MAGIC);
    out->cmd      = htons(cmd);
    out->reserved = 0;
    out->body_len = htonl(body_len);
    return 0;
}

/**
 * @brief  解码网络字节序协议包头并校验魔数与负载长度合法性
 * @param  raw      待解码的原始网络字节序包头指针
 * @param  cmd      输出解析后的主机字节序指令码
 * @param  body_len 输出解析后的主机字节序负载长度（字节）
 * @return 0 校验通过，-1 参数非法、魔数不匹配或长度越界
 */
static inline int pkg_header_decode(const pkg_header_t *raw, uint16_t *cmd, uint32_t *body_len)
{
    if (!raw || !cmd || !body_len) {
        return -1;
    }
    uint32_t magic = ntohl(raw->magic); /* magic: 转换为主机字节序的帧同步魔数 */
    if (magic != PKG_MAGIC) {
        return -1;
    }
    uint32_t len = ntohl(raw->body_len); /* len: 转换为主机字节序的负载长度 */
    if (len > PKG_MAX_BODY_LEN) {
        return -1;
    }
    *cmd      = ntohs(raw->cmd);
    *body_len = len;
    return 0;
}

#endif /* __PROTOCOL_H__ */
