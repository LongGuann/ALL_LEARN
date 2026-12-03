/**
 * @file    handler.c
 * @brief   服务端应用层业务协议分发与消息路由实现
 * @details 负责用户注册登录鉴权、在线列表同步、群聊与私聊消息转发、个人资料更新、AI 异步代理及五子棋对战信令路由。
 */

#include "handler.h"

#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#include "cJSON.h"
#include "client_mgr.h"
#include "db_file.h"
#include "log.h"
#include "net/http_service.h"
#include "protocol.h"

/**
 * @brief  从 cJSON 对象按区分大小写的键名安全提取字符串字段
 * @param  obj          源 cJSON 对象指针
 * @param  key          字段键名
 * @param  default_val  字段缺失或类型非字符串时返回的默认值
 * @return 字段字符串指针或 default_val
 */
static const char *json_get_str(const cJSON *obj, const char *key, const char *default_val)
{
    const cJSON *item = cJSON_GetObjectItemCaseSensitive(obj, key);
    if (cJSON_IsString(item) && item->valuestring != NULL) {
        return item->valuestring;
    }
    return default_val;
}

/**
 * @brief  从 cJSON 对象按区分大小写的键名安全提取整数字段
 * @param  obj          源 cJSON 对象指针
 * @param  key          字段键名
 * @param  default_val  字段缺失或类型非数值时返回的默认值
 * @return 字段整数值或 default_val
 */
static int json_get_int(const cJSON *obj, const char *key, int default_val)
{
    const cJSON *item = cJSON_GetObjectItemCaseSensitive(obj, key);
    if (cJSON_IsNumber(item)) {
        return item->valueint;
    }
    return default_val;
}

/**
 * @brief  将 cJSON 对象序列化为紧凑字符串并封包发送，内部自动释放序列化缓冲
 * @param  fd   目标客户端套接字描述符
 * @param  cmd  协议指令码
 * @param  obj  待发送的 cJSON 对象指针
 * @return 0 发送成功，-1 序列化失败或底层发送失败
 */
static int send_json_obj(int fd, uint16_t cmd, const cJSON *obj)
{
    char *str = cJSON_PrintUnformatted(obj); /* str: 紧凑序列化后的堆分配 JSON 文本 */
    if (!str) {
        return -1;
    }
    int ret = client_send_packet(fd, cmd, str);
    free(str);
    return ret;
}

/**
 * @brief  向客户端发送通用二元应答包 {ack, msg}
 * @param  fd   目标客户端套接字描述符
 * @param  cmd  应答协议指令码
 * @param  ack  应答状态码（1 成功，0 失败）
 * @param  msg  附带的中文状态提示文本，可为 NULL
 */
static void send_simple_ack(int fd, uint16_t cmd, int ack, const char *msg)
{
    cJSON *rsp = cJSON_CreateObject();
    cJSON_AddNumberToObject(rsp, "ack", ack);
    cJSON_AddStringToObject(rsp, "msg", msg ? msg : "");
    send_json_obj(fd, cmd, rsp);
    cJSON_Delete(rsp);
}

/**
 * @brief  将在线用户信息结构体转换为对应的 cJSON 对象节点
 * @param  u  在线用户信息结构体只读指针
 * @return 新建的 cJSON 对象指针，所有权移交调用方负责释放或挂载
 */
static cJSON *user_info_to_json(const user_info_t *u)
{
    cJSON *item = cJSON_CreateObject();
    cJSON_AddStringToObject(item, "account", u->account);
    cJSON_AddStringToObject(item, "nickname", u->nickname);
    cJSON_AddStringToObject(item, "ip", u->ip);
    cJSON_AddNumberToObject(item, "udp_port", u->udp_port);
    cJSON_AddStringToObject(item, "signature", u->signature);
    cJSON_AddNumberToObject(item, "avatar_id", u->avatar_id);
    return item;
}

/**
 * @brief  处理用户注册请求（CMD_REGISTER_REQ）并回发注册应答（CMD_REGISTER_ACK）
 * @param  conn  发起请求的客户端连接上下文
 * @param  root  已解析的请求 JSON 根对象
 */
static void handle_register(client_conn_t *conn, const cJSON *root)
{
    const char *account  = json_get_str(root, "account", "");  /* account : 待注册登录账号 */
    const char *password = json_get_str(root, "password", ""); /* password: 待注册登录密码 */
    const char *nickname = json_get_str(root, "nickname", ""); /* nickname: 期望昵称，空则默认沿用账号 */

    if (account[0] == '\0' || password[0] == '\0') {
        send_simple_ack(conn->fd, CMD_REGISTER_ACK, 0, "账号或密码不能为空");
        return;
    }

    db_user_record_t rec; /* rec: 待持久化写入的用户记录 */
    memset(&rec, 0, sizeof(rec));
    snprintf(rec.account, sizeof(rec.account), "%s", account);
    snprintf(rec.password, sizeof(rec.password), "%s", password);
    snprintf(rec.nickname, sizeof(rec.nickname), "%s",
             nickname[0] != '\0' ? nickname : account);
    snprintf(rec.signature, sizeof(rec.signature), "你好，我是 %s", rec.nickname);
    rec.avatar_id = 0;

    int ret = db_user_register(&rec); /* ret: 持久化注册状态码（0 成功，1 冲突，-1 I/O 错误） */
    if (ret == 0) {
        LOG_I("[Register] 新用户注册成功: account=%s, nickname=%s", rec.account, rec.nickname);
        send_simple_ack(conn->fd, CMD_REGISTER_ACK, 1, "注册成功");
    } else if (ret == 1) {
        LOG_W("[Register] 注册被拒(已存在): account=%s", rec.account);
        send_simple_ack(conn->fd, CMD_REGISTER_ACK, 0, "该账号已被注册");
    } else {
        LOG_E("[Register] 数据库写入失败: account=%s", rec.account);
        send_simple_ack(conn->fd, CMD_REGISTER_ACK, 0, "服务端存储异常");
    }
}

/**
 * @brief  连接池遍历回调：将已登录用户的 JSON 描述追加至目标数组
 * @param  c          当前遍历到的客户端连接上下文
 * @param  user_data  指向目标 cJSON 数组对象的指针
 * @return 恒返回 0 以继续遍历全部连接
 */
static int append_online_user_cb(client_conn_t *c, void *user_data)
{
    cJSON *users_arr = (cJSON *)user_data;
    if (c->is_logged_in) {
        cJSON_AddItemToArray(users_arr, user_info_to_json(&c->user));
    }
    return 0;
}

/**
 * @brief  构造当前全量在线用户列表并单播发送给指定客户端
 * @param  fd  目标客户端套接字描述符
 */
static void send_online_list_to_fd(int fd)
{
    cJSON *rsp   = cJSON_CreateObject(); /* rsp  : 顶层应答 JSON 对象 */
    cJSON *users = cJSON_CreateArray();  /* users: 在线用户信息 JSON 数组 */
    client_mgr_foreach(append_online_user_cb, users);
    cJSON_AddItemToObject(rsp, "users", users);

    send_json_obj(fd, CMD_ONLINE_LIST_RSP, rsp);
    cJSON_Delete(rsp);
}

/**
 * @brief  处理 TCP 通道私聊转发请求（CMD_PRIVATE_MSG），按目标账号定向投递
 * @param  conn  发送方客户端连接上下文
 * @param  root  已解析的请求 JSON 根对象
 */
static void handle_private_msg(client_conn_t *conn, const cJSON *root)
{
    if (!conn->is_logged_in) {
        return;
    }
    const char *to      = json_get_str(root, "to", "");      /* to     : 接收方用户账号 */
    const char *content = json_get_str(root, "content", ""); /* content: 私聊文本内容 */
    if (to[0] == '\0' || content[0] == '\0') {
        return;
    }

    client_conn_t *target = client_mgr_find_by_account(to); /* target: 接收方在线连接上下文 */
    if (!target) {
        LOG_W("[Private] 目标用户不在线: from=%s -> to=%s", conn->user.account, to);
        return;
    }

    cJSON *fwd = cJSON_CreateObject(); /* fwd: 补全发送方身份与服务端时间戳的转发帧对象 */
    cJSON_AddStringToObject(fwd, "from", conn->user.account);
    cJSON_AddStringToObject(fwd, "nickname", conn->user.nickname);
    cJSON_AddStringToObject(fwd, "to", to);
    cJSON_AddStringToObject(fwd, "content", content);
    cJSON_AddNumberToObject(fwd, "timestamp", (double)time(NULL));

    send_json_obj(target->fd, CMD_PRIVATE_MSG, fwd);
    cJSON_Delete(fwd);
    LOG_I("[Private] TCP 转发: %s -> %s: %s", conn->user.account, to, content);
}

/**
 * @brief  处理个人资料更新请求（CMD_PROFILE_UPDATE），落盘后向全员同步在线列表
 * @param  conn  发起修改的客户端连接上下文
 * @param  root  已解析的请求 JSON 根对象
 */
static void handle_profile_update(client_conn_t *conn, const cJSON *root)
{
    if (!conn->is_logged_in) {
        return;
    }
    const cJSON *sig_item = cJSON_GetObjectItemCaseSensitive(root, "signature");
    const cJSON *ava_item = cJSON_GetObjectItemCaseSensitive(root, "avatar_id");

    const char *new_sig = (cJSON_IsString(sig_item) && sig_item->valuestring) ? sig_item->valuestring : NULL; /* new_sig: 新个性签名，NULL 表示不更新 */
    int new_ava = cJSON_IsNumber(ava_item) ? ava_item->valueint : -1;                                         /* new_ava: 新头像编号，-1 表示不更新 */

    if (db_user_update_profile(conn->user.account, new_sig, new_ava) == 0) {
        if (new_sig) {
            snprintf(conn->user.signature, sizeof(conn->user.signature), "%s", new_sig);
        }
        if (new_ava >= 0) {
            conn->user.avatar_id = (uint8_t)new_ava;
        }
        LOG_I("[Profile] 用户 %s 更新资料: sig=\"%s\", avatar=%u",
              conn->user.account, conn->user.signature, conn->user.avatar_id);
        handler_broadcast_online_list();
    }
}

/**
 * @brief  处理用户登录鉴权请求（CMD_LOGIN_REQ），完成口令校验、重复登录拦截及全员上线广播
 * @param  conn  发起登录的客户端连接上下文
 * @param  root  已解析的登录请求 JSON 根对象
 */
static void handle_login(client_conn_t *conn, const cJSON *root)
{
    const char *account = json_get_str(root, "account", "");       /* account : 登录账号 */
    const char *password = json_get_str(root, "password", "");     /* password: 登录密码 */
    const char *ip = json_get_str(root, "ip", conn->peer_ip);      /* ip      : 客户端上报的 P2P 通信 IP，缺省回退至 TCP 对端 IP */
    int udp_port = json_get_int(root, "udp_port", 0);              /* udp_port: 客户端上报的 P2P UDP 监听端口 */

    if(account[0] == '\0' || password[0] == '\0') {
        send_simple_ack(conn->fd, CMD_LOGIN_ACK, 0, "账号或密码不能为空");
        return;
    }
    db_user_record_t rec; /* rec: 鉴权成功后从存储层读出的持久化用户记录 */
    if(db_user_verify(account, password, &rec) != 1) {
        send_simple_ack(conn->fd, CMD_LOGIN_ACK, 0, "账号或密码错误");
        return;
    }

    /* 禁止同一账号在不同连接上重复并发登录 */
    client_conn_t *other = client_mgr_find_by_account(account); /* other: 同账号已存在的在线连接指针 */
    if(other != NULL && other != conn) {
        send_simple_ack(conn->fd, CMD_LOGIN_ACK, 0, "该账号已经在其他设备登陆");
        return;
    }
    conn->is_logged_in = true;
    memset(&conn->user, 0, sizeof(conn->user));
    snprintf(conn->user.account, sizeof(conn->user.account), "%s", rec.account);
    snprintf(conn->user.nickname, sizeof(conn->user.nickname), "%s", rec.nickname);
    snprintf(conn->user.signature, sizeof(conn->user.signature), "%s", rec.signature);
    snprintf(conn->user.ip, sizeof(conn->user.ip), "%s",
            (ip && ip[0] != '\0') ? ip : conn->peer_ip);
    conn->user.udp_port = (uint16_t)udp_port;
    conn->user.avatar_id = rec.avatar_id;
    conn->user.is_online = 1;

    cJSON *rsp = cJSON_CreateObject(); /* rsp: 包含在线用户资料的登录应答 JSON 对象 */
    cJSON_AddNumberToObject(rsp, "ack", 1);
    cJSON_AddStringToObject(rsp, "msg", "登陆成功");
    cJSON_AddItemToObject(rsp, "user_info", user_info_to_json(&conn->user));
    send_json_obj(conn->fd, CMD_LOGIN_ACK, rsp);
    cJSON_Delete(rsp);

    LOG_I("[Login] 用户上线: account = %s, ip = %s, udp_port = %u",
         conn->user.account, conn->user.ip, conn->user.udp_port);
    handler_broadcast_online_list();

}

/**
 * @brief  连接池遍历回调：向单个已登录客户端发送预序列化好的在线列表负载
 * @param  c          当前遍历到的客户端连接上下文
 * @param  user_data  预序列化完成的 JSON 字符串只读指针
 * @return 恒返回 0 以继续遍历全部连接
 */
static int broadcast_raw_online_cb(client_conn_t *c, void *user_data) {
    const char *json_str = (const char *)user_data;
    if(c->is_logged_in) {
        client_send_packet(c->fd, CMD_ONLINE_LIST_RSP, json_str);
    }
    return 0;
}

/**
 * @brief  单次序列化当前全部在线用户列表并广播给所有已登录客户端
 */
void handler_broadcast_online_list(void)
{
    cJSON *rsp = cJSON_CreateObject();   /* rsp  : 顶层在线列表广播对象 */
    cJSON *users = cJSON_CreateArray();  /* users: 在线用户条目数组 */
    client_mgr_foreach(append_online_user_cb, users);
    cJSON_AddItemToObject(rsp, "users", users);

    /* 预先序列化为单一字符串并在各客户端间复用，避免广播循环内重复序列化 */
    char *json_str = cJSON_PrintUnformatted(rsp); /* json_str: 供全员复用的序列化 JSON 负载 */
    cJSON_Delete(rsp);
    if(!json_str) {
        return;
    }
    client_mgr_foreach(broadcast_raw_online_cb, json_str);
    free(json_str);
}

/**
 * @brief 聊天室群聊广播遍历上下文
 */
typedef struct {
    int         sender_fd; /* sender_fd: 消息发送方套接字描述符，用于广播时跳过发送者自身 */
    const char *json_str;  /* json_str : 预序列化的群聊广播 JSON 负载 */
} chat_broadcast_ctx_t;

/**
 * @brief  连接池遍历回调：向除发送方以外的所有已登录客户端转发群聊消息
 * @param  c          当前遍历到的客户端连接上下文
 * @param  user_data  指向 chat_broadcast_ctx_t 上下文的指针
 * @return 恒返回 0 以继续遍历全部连接
 */
static int broadcast_chat_cb(client_conn_t *c, void *user_data) {
    chat_broadcast_ctx_t *ctx = (chat_broadcast_ctx_t *)user_data;
    if (c->is_logged_in && c->fd != ctx->sender_fd) {
        client_send_packet(c->fd, CMD_CHATROOM_MSG, ctx->json_str);
    }
    return 0;
}

/**
 * @brief  处理多人聊天室群聊消息（CMD_CHATROOM_MSG），补充发送方身份后广播给其他在线成员
 * @param  conn  发言客户端连接上下文
 * @param  root  已解析的请求 JSON 根对象
 */
static void handle_chatroom_msg(client_conn_t *conn, const cJSON *root)
{
    if(!conn->is_logged_in) return;
    const char *content =  json_get_str(root, "content", ""); /* content: 群聊文本消息正文 */
    if(content[0] == '\0') return;

    cJSON *msg = cJSON_CreateObject(); /* msg: 补全发送者账号、昵称与时间戳的广播消息对象 */
    if(!msg) return;
    cJSON_AddStringToObject(msg, "from", conn->user.account);
    cJSON_AddStringToObject(msg, "nickname", conn->user.nickname);
    cJSON_AddStringToObject(msg, "content", content);
    cJSON_AddNumberToObject(msg, "timestamp", (double)time(NULL));

    char *json_str = cJSON_PrintUnformatted(msg); /* json_str: 预序列化群聊广播字符串 */
    cJSON_Delete(msg);
    if(!json_str) return;

    chat_broadcast_ctx_t ctx = {
        .sender_fd = conn->fd,
        .json_str = json_str
    };
    client_mgr_foreach(broadcast_chat_cb, &ctx);
    LOG_I("[Chatroom] %s(%s): %s", conn->user.account, conn->user.nickname, content);
    free(json_str);

}

/**
 * @brief  异步 AI HTTP 请求完成回调，将大模型答复封装为 CMD_AI_CHAT_RSP 回传客户端
 * @param  ok         上游大模型接口调用是否成功
 * @param  reply      回复正文或错误提示文本
 * @param  user_data  透传的客户端套接字描述符（按 intptr_t 编码）
 */
static void on_server_ai_reply(bool ok, const char *reply, void *user_data)
{
    /* 该回调运行在 HTTP 异步工作线程中，不阻塞 epoll 主事件循环 */
    int client_fd = (int)(intptr_t)user_data; /* client_fd: 原始发起 AI 请求的客户端 fd */
    cJSON *rsp = cJSON_CreateObject();
    cJSON_AddNumberToObject(rsp, "ok", ok ? 1 : 0);
    cJSON_AddStringToObject(rsp, "reply", reply ? reply : "");
    send_json_obj(client_fd, CMD_AI_CHAT_RSP, rsp);
    cJSON_Delete(rsp);
}

/**
 * @brief  处理终端 AI 代理提问请求（CMD_AI_CHAT_REQ），支持重置对话上下文或投递异步推理任务
 * @param  conn  发起请求的客户端连接上下文
 * @param  root  已解析的请求 JSON 根对象
 */
static void handle_ai_chat_req(client_conn_t *conn, const cJSON *root)
{
    if (json_get_int(root, "reset", 0) == 1) {
        http_ai_clear_history();
        LOG_I("[AI Proxy] fd=%d 清空 AI 多轮对话记忆", conn->fd);
        return;
    }
    const char *prompt = json_get_str(root, "prompt", ""); /* prompt: 客户端提交的提问文本 */
    if (prompt[0] == '\0') {
        return;
    }
    LOG_I("[AI Proxy] 代理转发 fd=%d 提问 -> DeepSeek: %.48s", conn->fd, prompt);
    if (http_service_ask_ai_async(prompt, on_server_ai_reply, (void *)(intptr_t)conn->fd) != 0) {
        on_server_ai_reply(false, "服务端 AI 异步队列繁忙，请稍后再试", (void *)(intptr_t)conn->fd);
    }
}

/**
 * @brief 五子棋公共信令广播遍历上下文
 */
typedef struct {
    int         sender_fd; /* sender_fd: 信令发起方套接字描述符，用于广播时排除自身 */
    const char *json_str;  /* json_str : 预序列化的五子棋信令 JSON 负载 */
} game_broadcast_ctx_t;

/**
 * @brief  连接池遍历回调：向除发起方外的所有已登录客户端广播五子棋对战信令
 * @param  c          当前遍历到的客户端连接上下文
 * @param  user_data  指向 game_broadcast_ctx_t 上下文的指针
 * @return 恒返回 0 以继续遍历全部连接
 */
static int broadcast_game_cb(client_conn_t *c, void *user_data)
{
    game_broadcast_ctx_t *ctx = (game_broadcast_ctx_t *)user_data;
    if (c->is_logged_in && c->fd != ctx->sender_fd) {
        client_send_packet(c->fd, CMD_GAME_MSG, ctx->json_str);
    }
    return 0;
}

/**
 * @brief  处理联网五子棋对战信令（CMD_GAME_MSG），支持定向私聊转发与聊天室公开广播
 * @param  conn  发送信令的客户端连接上下文
 * @param  root  已解析的信令 JSON 根对象
 */
static void handle_game_msg(client_conn_t *conn, const cJSON *root)
{
    if (!conn->is_logged_in) {
        return;
    }
    const char *action = json_get_str(root, "action", ""); /* action: 信令动作类型（如 invite/accept/move/reset） */
    const char *to     = json_get_str(root, "to", "");     /* to    : 目标账号，空串或 "chatroom" 表示公开广播 */
    int x              = json_get_int(root, "x", -1);      /* x     : 落子棋盘列坐标，无落子时为 -1 */
    int y              = json_get_int(root, "y", -1);      /* y     : 落子棋盘行坐标，无落子时为 -1 */
    int stone          = json_get_int(root, "stone", 0);   /* stone : 棋子阵营标识（0 无，1 黑子，2 白子） */
    if (action[0] == '\0') {
        return;
    }

    cJSON *fwd = cJSON_CreateObject(); /* fwd: 附加发送方身份信息后的标准化转发信令对象 */
    cJSON_AddStringToObject(fwd, "action", action);
    cJSON_AddStringToObject(fwd, "from", conn->user.account);
    cJSON_AddStringToObject(fwd, "nickname", conn->user.nickname);
    cJSON_AddStringToObject(fwd, "to", to);
    cJSON_AddNumberToObject(fwd, "x", x);
    cJSON_AddNumberToObject(fwd, "y", y);
    cJSON_AddNumberToObject(fwd, "stone", stone);

    if (to[0] == '\0' || strcmp(to, "chatroom") == 0) {
        char *s = cJSON_PrintUnformatted(fwd); /* s: 预序列化广播信令文本 */
        if (s) {
            game_broadcast_ctx_t ctx = { .sender_fd = conn->fd, .json_str = s };
            client_mgr_foreach(broadcast_game_cb, &ctx);
            free(s);
        }
        LOG_I("[Game] 广播五子棋信令: from=%s action=%s (%d,%d)", conn->user.account, action, x, y);
    } else {
        client_conn_t *target = client_mgr_find_by_account(to); /* target: 对手玩家在线连接上下文 */
        if (target) {
            send_json_obj(target->fd, CMD_GAME_MSG, fwd);
            LOG_I("[Game] 转发五子棋信令: %s -> %s action=%s (%d,%d)",
                  conn->user.account, to, action, x, y);
        } else {
            LOG_W("[Game] 目标玩家不在线: %s -> %s", conn->user.account, to);
        }
    }
    cJSON_Delete(fwd);
}

/**
 * @brief  协议帧统一分发入口，完成轻量指令快路径响应及 JSON 解析路由
 * @param  conn       来源客户端连接上下文指针
 * @param  cmd        解码后的主机字节序指令码
 * @param  json_body  以 '\0' 结尾的 JSON 负载文本，可为 NULL
 */
void handler_dispatch(client_conn_t *conn, uint16_t cmd, const char *json_body)
{
    /* 心跳包允许空负载，走快路径直接应答以跳过 JSON 解析开销 */
    if (cmd == CMD_HEARTBEAT) {
        client_send_packet(conn->fd, CMD_HEARTBEAT, "{\"status\":\"pong\"}");
        return;
    }

    /* 在线列表拉取不依赖请求负载，已登录即直接单播回发 */
    if (cmd == CMD_ONLINE_LIST_REQ) {
        if (conn->is_logged_in) {
            send_online_list_to_fd(conn->fd);
        }
        return;
    }

    cJSON *root = cJSON_Parse(json_body ? json_body : "{}"); /* root: 解析后的请求 JSON 语法树根节点 */
    if (!root) {
        LOG_W("[Dispatch] fd=%d JSON 解析失败 (cmd=0x%02X): %s", conn->fd, cmd,
              json_body ? json_body : "(null)");
        return;
    }

    switch (cmd) {
        case CMD_REGISTER_REQ:
            handle_register(conn, root);
            break;
        case CMD_LOGIN_REQ:
            handle_login(conn, root);
            break;
        case CMD_CHATROOM_MSG:
            handle_chatroom_msg(conn, root);
            break;
        case CMD_PRIVATE_MSG:
            handle_private_msg(conn, root);
            break;
        case CMD_PROFILE_UPDATE:
            handle_profile_update(conn, root);
            break;
        case CMD_AI_CHAT_REQ:
            handle_ai_chat_req(conn, root);
            break;
        case CMD_GAME_MSG:
            handle_game_msg(conn, root);
            break;
        default:
            LOG_W("[Dispatch] 未知指令 cmd=0x%02X (fd=%d)", cmd, conn->fd);
            break;
    }

    /* 统一释放解析树，确保各业务分支无内存泄漏 */
    cJSON_Delete(root);
}
