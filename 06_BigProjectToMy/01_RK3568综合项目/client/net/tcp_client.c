/**
 * @file    tcp_client.c
 * @brief   客户端 TCP 长连接管理、协议编解码与业务事件分发实现
 * @details 采用单工作线程结合 select() 多路复用与 RingBuffer 环形缓冲实现粘包/半包拆帧，
 *          通过 g_send_mtx 串行化多线程写套接字操作并保护套接字生命周期状态。
 */

#include "tcp_client.h"

#include <arpa/inet.h>
#include <errno.h>
#include <netinet/in.h>
#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/select.h>
#include <sys/socket.h>
#include <time.h>
#include <unistd.h>

#include "cJSON.h"
#include "log.h"
#include "protocol.h"
#include "ring_buffer.h"
#include "ui/ui_manager.h"

/* 模块运行态全局状态变量 */
static char            g_srv_ip[64]   = "127.0.0.1"; /* g_srv_ip: 目标服务端 IPv4 地址字符串 */
static uint16_t        g_srv_port     = 8888;        /* g_srv_port: 目标服务端 TCP 端口（主机字节序） */
static int             g_sock         = -1;          /* g_sock: 当前 TCP 连接套接字描述符，未连接时为 -1 */
static volatile bool   g_running      = false;       /* g_running: TCP 后台线程运行控制标志 */
static volatile bool   g_connected    = false;       /* g_connected: 当前是否与服务端处于已连接状态 */
static volatile bool   g_force_reconn = false;       /* g_force_reconn: 强制主动断开重连标志（用于登出重置会话） */
static pthread_t       g_tid;                        /* g_tid: TCP 后台工作线程句柄 */
static pthread_mutex_t g_send_mtx     = PTHREAD_MUTEX_INITIALIZER; /* g_send_mtx: 保护 g_sock/g_connected 读写与串行发送的互斥锁 */

/**
 * @brief  从 cJSON 对象中安全读取字符串字段
 * @param  obj  目标 cJSON 对象指针
 * @param  key  字段名（大小写敏感）
 * @param  def  字段不存在或非字符串时的默认返回值
 * @return 字段字符串指针或默认值 def
 */
static const char *j_str(const cJSON *obj, const char *key, const char *def)
{
    const cJSON *it = cJSON_GetObjectItemCaseSensitive(obj, key);
    return (cJSON_IsString(it) && it->valuestring) ? it->valuestring : def;
}

/**
 * @brief  从 cJSON 对象中安全读取整型字段
 * @param  obj  目标 cJSON 对象指针
 * @param  key  字段名（大小写敏感）
 * @param  def  字段不存在或非数值时的默认返回值
 * @return 字段整数值或默认值 def
 */
static int j_int(const cJSON *obj, const char *key, int def)
{
    const cJSON *it = cJSON_GetObjectItemCaseSensitive(obj, key);
    return cJSON_IsNumber(it) ? it->valueint : def;
}

/**
 * @brief  将服务端下发的用户信息 JSON 对象解析填充到 user_info_t 结构体
 * @param  uobj  用户信息 JSON 对象指针
 * @param  out   输出用户信息结构体指针
 */
static void parse_user_json(const cJSON *uobj, user_info_t *out)
{
    memset(out, 0, sizeof(*out));
    if (!cJSON_IsObject(uobj)) return;
    snprintf(out->account, sizeof(out->account), "%s", j_str(uobj, "account", ""));
    snprintf(out->nickname, sizeof(out->nickname), "%s", j_str(uobj, "nickname", ""));
    snprintf(out->ip, sizeof(out->ip), "%s", j_str(uobj, "ip", ""));
    out->udp_port  = (uint16_t)j_int(uobj, "udp_port", 0);
    snprintf(out->signature, sizeof(out->signature), "%s", j_str(uobj, "signature", ""));
    out->avatar_id = (uint8_t)j_int(uobj, "avatar_id", 0);
    out->is_online = 1;
}

/**
 * @brief  向 UI 事件队列投递 TCP 连接状态变更通知
 * @param  connected  当前是否已连接服务端
 * @param  msg        面向界面展示的状态提示文本
 */
static void post_tcp_state(bool connected, const char *msg)
{
    ui_event_t ev;
    memset(&ev, 0, sizeof(ev));
    ev.type = UI_EVT_TCP_STATE;
    ev.ok   = connected;
    snprintf(ev.text, sizeof(ev.text), "%s", msg ? msg : "");
    ui_post_event(&ev);
}

/**
 * @brief  循环将指定缓冲区完整写入套接字（调用方须已持有 g_send_mtx）
 * @param  fd   已连接的 TCP 套接字描述符
 * @param  buf  待发送字节流首地址
 * @param  len  待发送字节总数
 * @return 0 表示全部字节发送完成；-1 表示对端关闭或发生不可恢复写错误
 */
static int send_all_locked(int fd, const uint8_t *buf, size_t len)
{
    size_t sent = 0; /* sent: 已成功发送的累计字节数 */
    while (sent < len) {
        /* 使用 MSG_NOSIGNAL 避免对端异常断开时触发 SIGPIPE 导致进程退出 */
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

/**
 * @brief  封装协议帧头并线程安全地发送完整业务数据包
 * @param  cmd        协议指令字（主机字节序，由 pkg_header_encode 转为网络字节序）
 * @param  json_body  UTF-8 JSON 负载字符串，无负载指令可传 NULL
 * @return 0 表示发送成功；-1 表示未连接、帧头编码失败或发送失败
 */
static int send_packet(uint16_t cmd, const char *json_body)
{
    pthread_mutex_lock(&g_send_mtx);
    if (g_sock < 0 || !g_connected) {
        pthread_mutex_unlock(&g_send_mtx);
        return -1;
    }
    uint32_t body_len = json_body ? (uint32_t)strlen(json_body) : 0; /* body_len: JSON 报文体字节长度 */
    pkg_header_t hdr;                                                /* hdr: 网络字节序协议帧头 */
    if (pkg_header_encode(&hdr, cmd, body_len) != 0) {
        pthread_mutex_unlock(&g_send_mtx);
        return -1;
    }
    int rc = send_all_locked(g_sock, (const uint8_t *)&hdr, PKG_HEADER_SIZE);
    if (rc == 0 && body_len > 0) {
        rc = send_all_locked(g_sock, (const uint8_t *)json_body, body_len);
    }
    pthread_mutex_unlock(&g_send_mtx);
    return rc;
}

/**
 * @brief  将 cJSON 对象序列化为紧凑字符串并按协议帧发送
 * @param  cmd  协议指令字
 * @param  obj  待序列化的 cJSON 对象指针
 * @return 0 表示发送成功；-1 表示序列化失败或底层发送失败
 */
static int send_json_obj(uint16_t cmd, const cJSON *obj)
{
    char *s = cJSON_PrintUnformatted(obj);
    if (!s) return -1;
    int rc = send_packet(cmd, s);
    free(s);
    return rc;
}

/**
 * @brief  解析单个完整服务端协议帧并转化为 ui_event_t 投递至跨线程事件队列
 * @param  cmd   已解码的协议指令字
 * @param  body  以 '\0' 结尾的 JSON 负载字符串，可为 NULL
 */
static void handle_server_frame(uint16_t cmd, const char *body)
{
    if (cmd == CMD_HEARTBEAT) {
        return;
    }

    cJSON *root = cJSON_Parse(body ? body : "{}");
    if (!root) {
        LOG_W("[TCP Client] 解析服务端 JSON 失败: cmd=0x%02X", cmd);
        return;
    }

    ui_event_t ev; /* ev: 组装后投递给 UI 主线程的纯数据事件 */
    memset(&ev, 0, sizeof(ev));

    switch (cmd) {
        case CMD_REGISTER_ACK:
            ev.type = UI_EVT_REGISTER_ACK;
            ev.ok   = (j_int(root, "ack", 0) == 1);
            snprintf(ev.text, sizeof(ev.text), "%s", j_str(root, "msg", ""));
            ui_post_event(&ev);
            break;

        case CMD_LOGIN_ACK:
            ev.type = UI_EVT_LOGIN_ACK;
            ev.ok   = (j_int(root, "ack", 0) == 1);
            snprintf(ev.text, sizeof(ev.text), "%s", j_str(root, "msg", ""));
            if (ev.ok) {
                parse_user_json(cJSON_GetObjectItemCaseSensitive(root, "user_info"), &ev.self_user);
            }
            ui_post_event(&ev);
            break;

        case CMD_ONLINE_LIST_RSP: {
            ev.type = UI_EVT_ONLINE_LIST;
            ev.ok   = true;
            const cJSON *arr = cJSON_GetObjectItemCaseSensitive(root, "users");
            if (cJSON_IsArray(arr)) {
                int n = cJSON_GetArraySize(arr);
                for (int i = 0; i < n && ev.user_count < UI_MAX_ONLINE_USERS; i++) {
                    parse_user_json(cJSON_GetArrayItem(arr, i), &ev.users[ev.user_count]);
                    ev.user_count++;
                }
            }
            ui_post_event(&ev);
            break;
        }

        case CMD_CHATROOM_MSG:
            ev.type = UI_EVT_CHAT_MSG;
            ev.ok   = true;
            snprintf(ev.channel, sizeof(ev.channel), "chatroom");
            snprintf(ev.from, sizeof(ev.from), "%s", j_str(root, "from", ""));
            snprintf(ev.nickname, sizeof(ev.nickname), "%s", j_str(root, "nickname", ev.from));
            snprintf(ev.text, sizeof(ev.text), "%s", j_str(root, "content", ""));
            ui_post_event(&ev);
            break;

        case CMD_PRIVATE_MSG:
            ev.type = UI_EVT_CHAT_MSG;
            ev.ok   = true;
            snprintf(ev.from, sizeof(ev.from), "%s", j_str(root, "from", ""));
            snprintf(ev.channel, sizeof(ev.channel), "%s", ev.from);
            snprintf(ev.nickname, sizeof(ev.nickname), "%s", j_str(root, "nickname", ev.from));
            snprintf(ev.text, sizeof(ev.text), "%s", j_str(root, "content", ""));
            ui_post_event(&ev);
            break;

        case CMD_AI_CHAT_RSP:
            ev.type = UI_EVT_AI_REPLY;
            ev.ok   = (j_int(root, "ok", 0) == 1);
            snprintf(ev.text, sizeof(ev.text), "%s", j_str(root, "reply", ""));
            ui_post_event(&ev);
            break;

        case CMD_GAME_MSG:
            ev.type       = UI_EVT_GAME_MSG;
            ev.ok         = true;
            snprintf(ev.channel, sizeof(ev.channel), "%s", j_str(root, "action", ""));
            snprintf(ev.from, sizeof(ev.from), "%s", j_str(root, "from", ""));
            snprintf(ev.nickname, sizeof(ev.nickname), "%s", j_str(root, "nickname", ev.from));
            ev.game_x     = j_int(root, "x", -1);
            ev.game_y     = j_int(root, "y", -1);
            ev.game_stone = j_int(root, "stone", 0);
            ui_post_event(&ev);
            break;

        default:
            LOG_D("[TCP Client] 忽略未知指令 cmd=0x%02X", cmd);
            break;
    }

    cJSON_Delete(root);
}

/**
 * @brief  创建 TCP 套接字并尝试连接配置的服务端地址（带 4 秒建连/发送超时）
 * @return 成功返回已连接的套接字描述符 (>= 0)；失败返回 -1
 */
static int try_connect_server(void)
{
    int fd = socket(AF_INET, SOCK_STREAM, 0);
    if (fd < 0) return -1;

    /* 通过 SO_SNDTIMEO 约束阻塞 connect() 的超时上限为 4 秒 */
    struct timeval tv = { .tv_sec = 4, .tv_usec = 0 };
    setsockopt(fd, SOL_SOCKET, SO_SNDTIMEO, &tv, sizeof(tv));

    struct sockaddr_in srv; /* srv: 目标服务端 IPv4 套接字地址 */
    memset(&srv, 0, sizeof(srv));
    srv.sin_family = AF_INET;
    srv.sin_port   = htons(g_srv_port);
    if (inet_pton(AF_INET, g_srv_ip, &srv.sin_addr) != 1) {
        close(fd);
        return -1;
    }

    if (connect(fd, (struct sockaddr *)&srv, sizeof(srv)) < 0) {
        close(fd);
        return -1;
    }
    return fd;
}

/**
 * @brief  TCP 后台工作线程入口函数，负责自动重连、收包拆帧与周期性心跳保活
 * @param  arg  未使用线程参数
 * @return 恒返回 NULL
 */
static void *tcp_worker_thread(void *arg)
{
    (void)arg;
    ring_buffer_t rb; /* rb: 128KB 接收环形缓冲区，用于拼接 TCP 字节流并处理粘包/半包 */
    rb_init(&rb, 128 * 1024);

    uint8_t tmp[4096];                 /* tmp: 单次 recv() 临时读缓冲 */
    char    body[PKG_MAX_BODY_LEN + 1]; /* body: 拆帧提取后的完整 JSON 负载缓冲（预留 '\0'） */

    while (g_running) {
        post_tcp_state(false, "正在连接服务端...");
        int fd = try_connect_server();
        if (fd < 0) {
            LOG_W("[TCP Client] 连接 %s:%u 失败，3 秒后自动重连...", g_srv_ip, g_srv_port);
            /* 将 3 秒重连等待拆分为 100ms 步进，确保 tcp_client_stop() 可快速中断退出 */
            for (int i = 0; i < 30 && g_running; i++) {
                usleep(100 * 1000);
            }
            continue;
        }

        pthread_mutex_lock(&g_send_mtx);
        g_sock         = fd;
        g_connected    = true;
        g_force_reconn = false;
        pthread_mutex_unlock(&g_send_mtx);

        rb_reset(&rb);
        char msg[96]; /* msg: 上报给 UI 的已连接状态描述文本 */
        snprintf(msg, sizeof(msg), "已连接服务端 (%s:%u)", g_srv_ip, g_srv_port);
        LOG_I("[TCP Client] %s", msg);
        post_tcp_state(true, msg);

        time_t last_hb = time(NULL); /* last_hb: 上次发送应用层心跳包的时间戳（秒） */

        while (g_running && !g_force_reconn) {
            fd_set rfds;
            FD_ZERO(&rfds);
            FD_SET(fd, &rfds);
            /* 1 秒 select 超时兼顾退出响应与定时心跳触发 */
            struct timeval tv = { .tv_sec = 1, .tv_usec = 0 };

            int sel = select(fd + 1, &rfds, NULL, NULL, &tv);
            if (sel < 0) {
                if (errno == EINTR) continue;
                break;
            }

            if (sel > 0 && FD_ISSET(fd, &rfds)) {
                ssize_t n = recv(fd, tmp, sizeof(tmp), 0);
                if (n <= 0) {
                    LOG_W("[TCP Client] 服务端断开连接，准备自动重连");
                    break;
                }
                rb_write(&rb, tmp, (size_t)n);

                /* 持续从环形缓冲区按协议头魔数与长度字段拆解完整业务帧 */
                while (rb_readable(&rb) >= PKG_HEADER_SIZE) {
                    pkg_header_t raw_hdr; /* raw_hdr: 窥视到的未消费协议头 */
                    rb_peek(&rb, &raw_hdr, PKG_HEADER_SIZE);

                    uint16_t cmd = 0;      /* cmd: 解码出的指令字 */
                    uint32_t body_len = 0; /* body_len: 解码出的负载字节长度 */
                    if (pkg_header_decode(&raw_hdr, &cmd, &body_len) != 0) {
                        /* 帧头魔数或长度异常时按单字节滑动重同步 */
                        rb_consume(&rb, 1);
                        continue;
                    }
                    if (rb_readable(&rb) < PKG_HEADER_SIZE + body_len) {
                        /* 当前为半包，等待后续 recv 补齐负载 */
                        break;
                    }
                    rb_consume(&rb, PKG_HEADER_SIZE);
                    if (body_len > 0) {
                        rb_read(&rb, body, body_len);
                    }
                    body[body_len] = '\0';
                    handle_server_frame(cmd, body);
                }
            }

            /* 每 10 秒发送一次应用层心跳保活，发送失败视为连接失效并退出内循环重连 */
            time_t now = time(NULL);
            if (now - last_hb >= 10) {
                last_hb = now;
                if (send_packet(CMD_HEARTBEAT, NULL) != 0) {
                    break;
                }
            }
        }

        pthread_mutex_lock(&g_send_mtx);
        g_connected = false;
        if (g_sock >= 0) {
            close(g_sock);
            g_sock = -1;
        }
        pthread_mutex_unlock(&g_send_mtx);

        if (g_running) {
            post_tcp_state(false, "连接已断开，重连中...");
            usleep(500 * 1000);
        }
    }

    rb_destroy(&rb);
    LOG_I("[TCP Client] 后台线程已安全退出");
    return NULL;
}

/**
 * @brief  配置服务端地址并启动 TCP 后台工作线程
 * @param  server_ip    服务端 IPv4 地址字符串，为 NULL 或空串时保持现有值
 * @param  server_port  服务端端口号（主机字节序），为 0 时默认 8888
 * @return 0 表示启动成功或已在运行；-1 表示创建后台线程失败
 */
int tcp_client_start(const char *server_ip, uint16_t server_port)
{
    if (g_running) return 0;
    if (server_ip && server_ip[0] != '\0') {
        snprintf(g_srv_ip, sizeof(g_srv_ip), "%s", server_ip);
    }
    g_srv_port = server_port ? server_port : 8888;
    g_running  = true;

    if (pthread_create(&g_tid, NULL, tcp_worker_thread, NULL) != 0) {
        g_running = false;
        return -1;
    }
    return 0;
}

/**
 * @brief  停止 TCP 工作线程，通过 shutdown 唤醒阻塞中的 I/O 并等待线程回收
 */
void tcp_client_stop(void)
{
    if (!g_running) return;
    g_running = false;

    pthread_mutex_lock(&g_send_mtx);
    if (g_sock >= 0) {
        shutdown(g_sock, SHUT_RDWR);
    }
    pthread_mutex_unlock(&g_send_mtx);

    pthread_join(g_tid, NULL);
}

/**
 * @brief  获取当前 TCP 连接状态
 * @return true 表示已连接服务端；false 表示未连接
 */
bool tcp_client_is_connected(void)
{
    return g_connected;
}

/**
 * @brief  置位强制重连标志并关闭当前连接读写通道，促使工作线程重新建连
 */
void tcp_client_reconnect(void)
{
    g_force_reconn = true;
    pthread_mutex_lock(&g_send_mtx);
    if (g_sock >= 0) {
        shutdown(g_sock, SHUT_RDWR);
    }
    pthread_mutex_unlock(&g_send_mtx);
}

/**
 * @brief  构造并发送用户注册请求 (CMD_REGISTER_REQ)
 * @param  account   注册账号
 * @param  password  账号密码
 * @param  nickname  用户昵称，为空时回退使用 account
 * @param  local_ip  本机 IPv4 地址，为空时回退使用 "127.0.0.1"
 * @param  udp_port  本机 UDP P2P 监听端口（主机字节序）
 * @return 0 表示发送成功；-1 表示未连接或发送失败
 */
int tcp_client_send_register(const char *account, const char *password,
                             const char *nickname, const char *local_ip, uint16_t udp_port)
{
    cJSON *j = cJSON_CreateObject();
    cJSON_AddStringToObject(j, "account", account);
    cJSON_AddStringToObject(j, "password", password);
    cJSON_AddStringToObject(j, "nickname", nickname ? nickname : account);
    cJSON_AddStringToObject(j, "ip", local_ip ? local_ip : "127.0.0.1");
    cJSON_AddNumberToObject(j, "udp_port", udp_port);
    int rc = send_json_obj(CMD_REGISTER_REQ, j);
    cJSON_Delete(j);
    return rc;
}

/**
 * @brief  构造并发送用户登录请求 (CMD_LOGIN_REQ)
 * @param  account   登录账号
 * @param  password  登录密码
 * @param  local_ip  本机 IPv4 地址，为空时回退使用 "127.0.0.1"
 * @param  udp_port  本机 UDP P2P 监听端口（主机字节序）
 * @return 0 表示发送成功；-1 表示未连接或发送失败
 */
int tcp_client_send_login(const char *account, const char *password,
                          const char *local_ip, uint16_t udp_port)
{
    cJSON *j = cJSON_CreateObject();
    cJSON_AddStringToObject(j, "account", account);
    cJSON_AddStringToObject(j, "password", password);
    cJSON_AddStringToObject(j, "ip", local_ip ? local_ip : "127.0.0.1");
    cJSON_AddNumberToObject(j, "udp_port", udp_port);
    int rc = send_json_obj(CMD_LOGIN_REQ, j);
    cJSON_Delete(j);
    return rc;
}

/**
 * @brief  发送拉取在线用户列表请求 (CMD_ONLINE_LIST_REQ)
 * @return 0 表示发送成功；-1 表示未连接或发送失败
 */
int tcp_client_send_online_list_req(void)
{
    return send_packet(CMD_ONLINE_LIST_REQ, NULL);
}

/**
 * @brief  构造并发送公共聊天室广播消息 (CMD_CHATROOM_MSG)
 * @param  content  消息正文内容
 * @return 0 表示发送成功；-1 表示未连接或发送失败
 */
int tcp_client_send_chatroom_msg(const char *content)
{
    cJSON *j = cJSON_CreateObject();
    cJSON_AddStringToObject(j, "content", content);
    int rc = send_json_obj(CMD_CHATROOM_MSG, j);
    cJSON_Delete(j);
    return rc;
}

/**
 * @brief  构造并发送服务端中转私聊消息 (CMD_PRIVATE_MSG)
 * @param  to_account  目标接收方账号
 * @param  content     私聊消息正文
 * @return 0 表示发送成功；-1 表示未连接或发送失败
 */
int tcp_client_send_private_msg(const char *to_account, const char *content)
{
    cJSON *j = cJSON_CreateObject();
    cJSON_AddStringToObject(j, "to", to_account);
    cJSON_AddStringToObject(j, "content", content);
    int rc = send_json_obj(CMD_PRIVATE_MSG, j);
    cJSON_Delete(j);
    return rc;
}

/**
 * @brief  构造并发送个人资料修改请求 (CMD_PROFILE_UPDATE)
 * @param  signature  新个性签名文本，为 NULL 时发送空串
 * @param  avatar_id  新头像索引编号
 * @return 0 表示发送成功；-1 表示未连接或发送失败
 */
int tcp_client_send_profile_update(const char *signature, uint8_t avatar_id)
{
    cJSON *j = cJSON_CreateObject();
    cJSON_AddStringToObject(j, "signature", signature ? signature : "");
    cJSON_AddNumberToObject(j, "avatar_id", avatar_id);
    int rc = send_json_obj(CMD_PROFILE_UPDATE, j);
    cJSON_Delete(j);
    return rc;
}

/**
 * @brief  构造并发送服务端代理 AI 对话请求 (CMD_AI_CHAT_REQ)
 * @param  prompt  用户提问文本，为 NULL 时发送空串
 * @param  reset   是否清空服务端侧的历史上下文
 * @return 0 表示发送成功；-1 表示未连接或发送失败
 */
int tcp_client_send_ai_req(const char *prompt, bool reset)
{
    cJSON *j = cJSON_CreateObject();
    cJSON_AddStringToObject(j, "prompt", prompt ? prompt : "");
    cJSON_AddNumberToObject(j, "reset", reset ? 1 : 0);
    int rc = send_json_obj(CMD_AI_CHAT_REQ, j);
    cJSON_Delete(j);
    return rc;
}

/**
 * @brief  构造并发送联机棋类对战信令或落子数据包 (CMD_GAME_MSG)
 * @param  action      对战动作类型字符串，为 NULL 时发送空串
 * @param  to_account  目标对手账号，为 NULL 时默认发送至 "chatroom"
 * @param  x           棋盘列坐标
 * @param  y           棋盘行坐标
 * @param  stone       棋子阵营值
 * @return 0 表示发送成功；-1 表示未连接或发送失败
 */
int tcp_client_send_game_msg(const char *action, const char *to_account, int x, int y, int stone)
{
    cJSON *j = cJSON_CreateObject();
    cJSON_AddStringToObject(j, "action", action ? action : "");
    cJSON_AddStringToObject(j, "to", to_account ? to_account : "chatroom");
    cJSON_AddNumberToObject(j, "x", x);
    cJSON_AddNumberToObject(j, "y", y);
    cJSON_AddNumberToObject(j, "stone", stone);
    int rc = send_json_obj(CMD_GAME_MSG, j);
    cJSON_Delete(j);
    return rc;
}
