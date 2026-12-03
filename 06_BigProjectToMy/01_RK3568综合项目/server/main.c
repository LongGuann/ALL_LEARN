/**
 * @file    main.c
 * @brief   基于 Linux epoll 的并发 TCP 即时通信服务端主入口
 * @details 采用单线程非阻塞 epoll LT 事件循环处理多客户端接入、字节流拆包与心跳超时巡检，后台挂载异步 HTTP 线程提供 AI 代理服务。
 */

#include <arpa/inet.h>
#include <asm-generic/errno-base.h>
#include <asm-generic/errno.h>
#include <errno.h>
#include <fcntl.h>
#include <netinet/in.h>
#include <signal.h>
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/epoll.h>
#include <sys/socket.h>
#include <time.h>
#include <unistd.h>

#include "client_mgr.h"
#include "db_file.h"
#include "handler.h"
#include "log.h"
#include "net/http_service.h"
#include "protocol.h"
#include "ring_buffer.h"

#define DEFAULT_PORT      8888             /* DEFAULT_PORT    : 默认服务端 TCP 监听端口号 */
#define MAX_EPOLL_EVENTS  64               /* MAX_EPOLL_EVENTS: 单次 epoll_wait 最多返回的就绪事件数 */
#define DB_FILE_PATH      "data/users.dat" /* DB_FILE_PATH    : 用户账户持久化数据文件路径 */

/* g_running: 服务端主事件循环运行标志，1 表示持续运行，收到 SIGINT/SIGTERM 后置 0 触发优雅退出 */
static volatile sig_atomic_t g_running = 1;

/**
 * @brief  进程终止信号处理回调，置位退出标志以结束主事件循环
 * @param  sig  捕获到的 POSIX 信号编号
 */
static void on_signal(int sig)
{
    (void)sig;
    g_running = 0;
}

/**
 * @brief  将指定文件描述符配置为非阻塞 I/O 模式（O_NONBLOCK）
 * @param  fd  目标套接字或文件描述符
 * @return 0 设置成功，-1 fcntl 调用失败
 */
static int set_nonblocking(int fd)
{
    int flags = fcntl(fd, F_GETFL, 0);
    if (flags < 0) {
        return -1;
    }
    return fcntl(fd, F_SETFL, flags | O_NONBLOCK);
}

/**
 * @brief  创建非阻塞 TCP 监听套接字，启用地址复用并绑定至全网卡指定端口
 * @param  port  监听 TCP 端口号（主机字节序）
 * @return 成功返回监听套接字描述符，失败返回 -1
 */
static int create_listen_socket(uint16_t port)
{
    int fd = socket(AF_INET, SOCK_STREAM, 0); /* fd: 服务端监听 TCP 套接字描述符 */
    if (fd < 0) {
        LOG_E("socket() 失败: %s", strerror(errno));
        return -1;
    }

    /* 开启 SO_REUSEADDR，允许服务端重启时立即复用处于 TIME_WAIT 状态的监听端口 */
    int opt = 1;
    setsockopt(fd, SOL_SOCKET, SO_REUSEADDR, &opt, sizeof(opt));

    struct sockaddr_in addr; /* addr: IPv4 监听绑定地址结构 */
    memset(&addr, 0, sizeof(addr));
    addr.sin_family      = AF_INET;
    addr.sin_addr.s_addr = htonl(INADDR_ANY);
    addr.sin_port        = htons(port);

    if (bind(fd, (struct sockaddr *)&addr, sizeof(addr)) < 0) {
        LOG_E("bind(%u) 失败: %s", port, strerror(errno));
        close(fd);
        return -1;
    }

    if (listen(fd, 64) < 0) {
        LOG_E("listen() 失败: %s", strerror(errno));
        close(fd);
        return -1;
    }

    set_nonblocking(fd);
    return fd;
}

/**
 * @brief  统一清理断开的客户端连接，从 epoll 移除并释放槽位，若此前已登录则广播最新在线列表
 * @param  epfd       epoll 实例描述符
 * @param  client_fd  待关闭的客户端套接字描述符
 * @param  reason     断开原因描述字符串，用于日志审计
 */
static void close_client_connection(int epfd, int client_fd, const char *reason)
{
    client_conn_t *conn = client_mgr_find_by_fd(client_fd);
    bool was_logged_in = false; /* was_logged_in: 记录断开前该连接是否处于已登录状态 */
    if (conn) {
        was_logged_in = conn->is_logged_in;
        LOG_I("断开连接 fd=%d (%s, user=%s): %s",
              client_fd, conn->peer_ip,
              was_logged_in ? conn->user.account : "未登录",
              reason ? reason : "unknown");
    }

    epoll_ctl(epfd, EPOLL_CTL_DEL, client_fd, NULL);
    client_mgr_remove(client_fd);

    if (was_logged_in) {
        handler_broadcast_online_list();
    }
}

/**
 * @brief  从客户端接收环形缓冲区连续解析全部完整协议帧并逐帧投递至业务分发器
 * @param  conn  待解包的客户端连接上下文指针
 */
static void unpack_and_dispatch_all(client_conn_t *conn)
{
    /* body_buf: 单线程事件循环复用的静态负载提取缓冲，末尾预留 1 字节存放 '\0' */
    static char body_buf[PKG_MAX_BODY_LEN + 1];

    while (rb_readable(&conn->rx_buf) >= PKG_HEADER_SIZE) {
        pkg_header_t raw_hdr; /* raw_hdr: 从环形缓冲区头部预读出的原始包头 */
        rb_peek(&conn->rx_buf, &raw_hdr, PKG_HEADER_SIZE);

        uint16_t cmd = 0;      /* cmd     : 解码后的协议指令号 */
        uint32_t body_len = 0; /* body_len: 解码后的 JSON 负载字节数 */
        if (pkg_header_decode(&raw_hdr, &cmd, &body_len) != 0) {
            /* 魔数校验失败或长度非法，按字节滑动丢弃以重新对齐有效帧头 */
            rb_consume(&conn->rx_buf, 1);
            continue;
        }

        if (rb_readable(&conn->rx_buf) < PKG_HEADER_SIZE + body_len) {
            /* 发生半包，保留当前缓冲内容等待后续可读事件补齐 */
            break;
        }

        /* 完整帧已就绪，依次消费包头并读出负载文本 */
        rb_consume(&conn->rx_buf, PKG_HEADER_SIZE);
        if (body_len > 0) {
            rb_read(&conn->rx_buf, body_buf, body_len);
        }
        body_buf[body_len] = '\0';

        handler_dispatch(conn, cmd, body_buf);
    }
}

/**
 * @brief  循环接收监听队列中所有待接入的新 TCP 连接，登记连接池并加入 epoll 监控
 * @param  epfd       epoll 实例描述符
 * @param  listen_fd  服务端非阻塞监听套接字描述符
 */
static void handle_accept(int epfd, int listen_fd)
{
    /* 非阻塞监听套接字循环 accept 直至返回 EAGAIN，避免突发并发建连残留积压 */
    while(1) {
        struct sockaddr_in cli_addr;          /* cli_addr: 新接入客户端的 IPv4 地址信息 */
        socklen_t cli_len = sizeof(cli_addr); /* cli_len : 地址结构体长度 */
        int cfd = accept(listen_fd, (struct sockaddr *)&cli_addr, &cli_len); /* cfd: 新建立的客户端连接套接字 */
        if(cfd < 0) {
            if(errno == EAGAIN || errno == EWOULDBLOCK) {
                break;
            }
            LOG_W("accept() errpr: %s", strerror(errno));
            break;
        }

    set_nonblocking(cfd);

    char ip_str[16] = {0}; /* ip_str: 客户端点分十进制 IPv4 地址文本 */
    inet_ntop(AF_INET, &cli_addr.sin_addr, ip_str, sizeof(ip_str));

    if(!client_mgr_add(cfd, ip_str)) {
        close(cfd);
        continue;
    }

    struct epoll_event ev;
    ev.events = EPOLLIN;
    ev.data.fd = cfd;
    if(epoll_ctl(epfd, EPOLL_CTL_ADD, cfd, &ev) < 0) {
        client_mgr_remove(cfd);
        continue;
    }

    LOG_I("新客户端接入: fd = %d, ip = %s:%u", cfd, ip_str, ntohs(cli_addr.sin_port));
    }

}

/**
 * @brief  读取就绪客户端套接字的字节流，写入环形缓冲区并触发协议拆包分发
 * @param  epfd       epoll 实例描述符
 * @param  client_fd  触发 EPOLLIN 的客户端套接字描述符
 */
static void handle_client_data(int epfd, int client_fd)
{
    client_conn_t *conn = client_mgr_find_by_fd(client_fd);
    if(conn == NULL) {
         return;
    }
    uint8_t buf[4096]; /* buf: 单次 recv 临时读缓冲区（4KB） */
    ssize_t n = recv(client_fd, buf, sizeof(buf), 0); /* n: 实际读取字节数，0 表示对端关闭，<0 表示错误 */
    if(n == 0) {
         close_client_connection(epfd, client_fd, "对端主动断开");
         return;
    }
    if(n < 0) {
         if(errno == EAGAIN || errno == EWOULDBLOCK || errno == EINTR) {
            return;
         }
         close_client_connection(epfd, client_fd, strerror(errno));
         return;
    }

    conn->last_active = time(NULL);

    size_t written = rb_write(&conn->rx_buf, buf, (size_t)n); /* written: 实际写入连接环形缓冲区的字节数 */
    if(written < (size_t)n) {
        /* 接收环形缓冲溢出表明持续恶意发包或异常堆积，主动断开保护内存 */
        LOG_W("缓冲区已满");
        close_client_connection(epfd, client_fd, "接受缓冲区溢出");
        return;
    }

    unpack_and_dispatch_all(conn);

}

/**
 * @brief 心跳超时巡检收集上下文
 */
typedef struct {
    time_t now;              /* now  : 本轮巡检基准 Unix 时间戳（秒） */
    int    fds[MAX_CLIENTS]; /* fds  : 待踢出的超时客户端套接字描述符列表 */
    int    count;            /* count: 已收集的超时连接数量 */
} timeout_ctx_t;

/**
 * @brief  连接池遍历回调：筛选超过心跳超时阈值的客户端套接字并记录至待清理数组
 * @param  conn       当前遍历到的客户端连接上下文
 * @param  user_data  指向 timeout_ctx_t 收集上下文的指针
 * @return 恒返回 0 以完成全量巡检
 */
static int collect_timeout_cb(client_conn_t *conn, void *user_data) {
    timeout_ctx_t *ctx = (timeout_ctx_t *)user_data;
    if(ctx->now - conn->last_active > HEARTBEAT_TIMEOUT_S) {
        ctx->fds[ctx->count++] = conn->fd;
    }
    return 0;
}

/**
 * @brief  巡检并清理超过 HEARTBEAT_TIMEOUT_S 秒无活跃数据的僵死连接
 * @param  epfd  epoll 实例描述符
 */
static void check_heartbeat_timeout(int epfd)
{
    timeout_ctx_t ctx; /* ctx: 两阶段清理上下文，避免在遍历连接池期间就地修改槽位 */
    ctx.now = time(NULL);
    ctx.count = 0;

    client_mgr_foreach(collect_timeout_cb, &ctx);

    for(int i = 0; i < ctx.count; i++) {
        close_client_connection(epfd, ctx.fds[i], "心跳超时(30S)");
    }
}

/**
 * @brief  即时通信服务端进程主入口，完成资源初始化、epoll 事件循环及信号驱动优雅退出
 * @param  argc  命令行参数个数
 * @param  argv  命令行参数数组，argv[1] 可选指定 TCP 监听端口号
 * @return 0 正常退出，1 初始化失败异常退出
 */
int main(int argc, char *argv[])
{
    uint16_t port = DEFAULT_PORT; /* port: 实际生效的服务端 TCP 监听端口 */
    if (argc >= 2) {
        port = (uint16_t)atoi(argv[1]);
    }

    signal(SIGINT, on_signal);
    signal(SIGTERM, on_signal);
    /* 忽略 SIGPIPE，防止向已关闭套接字写入数据时触发进程异常终止 */
    signal(SIGPIPE, SIG_IGN);

    log_init(LOG_LEVEL_DEBUG, NULL);
    LOG_I("====== RK3568 Smart IM Server 启动中 (port=%u) ======", port);

    if (db_init(DB_FILE_PATH) != 0) {
        return 1;
    }
    client_mgr_init();

    /* 加载配置并启动后台异步 HTTP 线程，为嵌入式终端代理调用大模型接口 */
    app_config_t srv_cfg; /* srv_cfg: 服务端加载的公共配置结构体 */
    app_config_load("client/config.json", &srv_cfg);
    http_service_start(&srv_cfg);

    int listen_fd = create_listen_socket(port); /* listen_fd: 服务端主监听 TCP 套接字 */
    if (listen_fd < 0) {
        client_mgr_destroy();
        return 1;
    }

    int epfd = epoll_create1(0); /* epfd: Linux epoll 事件多路复用实例描述符 */
    if (epfd < 0) {
        LOG_E("epoll_create1() 失败: %s", strerror(errno));
        close(listen_fd);
        client_mgr_destroy();
        return 1;
    }

    struct epoll_event ev;
    ev.events  = EPOLLIN;
    ev.data.fd = listen_fd;
    if (epoll_ctl(epfd, EPOLL_CTL_ADD, listen_fd, &ev) < 0) {
        LOG_E("epoll_ctl ADD listen_fd 失败: %s", strerror(errno));
        close(epfd);
        close(listen_fd);
        client_mgr_destroy();
        return 1;
    }

    LOG_I("服务端监听就绪：0.0.0.0:%u (epoll LT 模式，心跳超时 %ds)", port, HEARTBEAT_TIMEOUT_S);

    struct epoll_event events[MAX_EPOLL_EVENTS]; /* events         : epoll_wait 就绪事件输出数组 */
    time_t last_check_time = time(NULL);         /* last_check_time: 上次执行心跳超时巡检的时间戳（秒） */

    while (g_running) {
        /* 最长阻塞 1000ms，保证无网络事件时仍可按周期驱动心跳超时检查 */
        int nfds = epoll_wait(epfd, events, MAX_EPOLL_EVENTS, 1000); /* nfds: 本轮就绪事件数 */
        if (nfds < 0) {
            if (errno == EINTR) {
                continue;
            }
            LOG_E("epoll_wait() 失败: %s", strerror(errno));
            break;
        }

        for (int i = 0; i < nfds; i++) {
            int fd = events[i].data.fd;
            if (fd == listen_fd) {
                handle_accept(epfd, listen_fd);
            } else if (events[i].events & (EPOLLERR | EPOLLHUP)) {
                close_client_connection(epfd, fd, "EPOLLERR/EPOLLHUP");
            } else if (events[i].events & EPOLLIN) {
                handle_client_data(epfd, fd);
            }
        }

        /* 每隔 2 秒执行一次全量心跳超时巡检 */
        time_t now = time(NULL);
        if (now - last_check_time >= 2) {
            check_heartbeat_timeout(epfd);
            last_check_time = now;
        }
    }

    LOG_I("服务端正在优雅关闭...");
    http_service_stop();
    close(epfd);
    close(listen_fd);
    client_mgr_destroy();
    log_close();
    return 0;
}
