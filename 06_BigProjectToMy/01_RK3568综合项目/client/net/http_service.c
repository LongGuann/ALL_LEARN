/**
 * @file    http_service.c
 * @brief   客户端配置加载、HTTP/HTTPS 同步请求及异步工作线程服务实现
 * @details 实时天气采用原生 TCP Socket 构造 HTTP/1.1 GET 请求（RK3568 静态链接下使用原生 UDP DNS 规避 NSS 依赖）；
 *          大模型对话在启用 IM_USE_LIBCURL 时通过 libcurl 发送 HTTPS POST 请求，并由单工作线程环形队列异步调度。
 */

#include "http_service.h"

#include <asm-generic/socket.h>
#include <bits/types/struct_timeval.h>
#include <arpa/inet.h>
#include <ctype.h>
#include <errno.h>
#include <fcntl.h>
#include <netdb.h>
#include <netinet/in.h>
#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <sys/time.h>
#include <sys/types.h>
#include <time.h>
#include <unistd.h>

#ifdef IM_USE_LIBCURL
#include <curl/curl.h>
#endif

#include "cJSON.h"
#include "log.h"

/* =========================================================================
 * 一、外部配置文件加载
 * ========================================================================= */

/**
 * @brief  从 cJSON 对象中安全读取字符串字段
 * @param  obj  目标 cJSON 对象指针
 * @param  key  字段名（大小写敏感）
 * @param  def  字段缺失或非字符串时的默认返回值
 * @return 字段对应的字符串指针或默认值 def
 */
static const char *j_str(const cJSON *obj, const char *key, const char *def)
{
    const cJSON *it = cJSON_GetObjectItemCaseSensitive(obj, key);
    return (cJSON_IsString(it) && it->valuestring) ? it->valuestring : def;
}

/**
 * @brief  从 cJSON 对象中安全读取数值字段
 * @param  obj  目标 cJSON 对象指针
 * @param  key  字段名（大小写敏感）
 * @param  def  字段缺失或非数值时的默认返回值
 * @return 字段对应的双精度浮点值或默认值 def
 */
static double j_num(const cJSON *obj, const char *key, double def)
{
    const cJSON *it = cJSON_GetObjectItemCaseSensitive(obj, key);
    return cJSON_IsNumber(it) ? it->valuedouble : def;
}

/**
 * @brief  使用 POSIX 文件 IO 读取并解析 JSON 配置文件
 * @param  path  配置文件路径
 * @param  cfg   输出配置结构体指针；无论加载是否成功均先写入安全默认值
 * @return 0 表示读取并解析成功；-1 表示参数非法、文件打开失败或 JSON 解析失败
 */
int app_config_load(const char *path, app_config_t *cfg)
{
    if (!cfg) {
        return -1;
    }
    /* 先填充默认安全配置，确保配置文件缺失或部分字段缺省时系统仍可启动 */
    memset(cfg, 0, sizeof(*cfg));
    snprintf(cfg->server_ip, sizeof(cfg->server_ip), "127.0.0.1");
    cfg->server_port = 8888;
    cfg->udp_port    = 9001;
    snprintf(cfg->weather_city, sizeof(cfg->weather_city), "北京");
    cfg->weather_lat = 39.9042;
    cfg->weather_lon = 116.4074;
    snprintf(cfg->ai_api_url, sizeof(cfg->ai_api_url), "https://api.deepseek.com/chat/completions");
    snprintf(cfg->ai_model, sizeof(cfg->ai_model), "deepseek-chat");
    snprintf(cfg->ai_system_prompt, sizeof(cfg->ai_system_prompt),
             "你是运行在 RK3568 嵌入式终端上的智能助手，请用简洁中文回答。");

    if (!path) {
        return -1;
    }

    int fd = open(path, O_RDONLY);
    if (fd < 0) {
        LOG_W("未找到配置文件 %s (%s)，将使用默认配置", path, strerror(errno));
        return -1;
    }

    char buf[8192]; /* buf: 配置文件原始内容读取缓冲区 */
    ssize_t n = read(fd, buf, sizeof(buf) - 1);
    close(fd);
    if (n <= 0) {
        LOG_W("配置文件 %s 为空", path);
        return -1;
    }
    buf[n] = '\0';

    cJSON *root = cJSON_Parse(buf);
    if (!root) {
        LOG_E("解析配置文件 %s JSON 失败", path);
        return -1;
    }

    snprintf(cfg->server_ip, sizeof(cfg->server_ip), "%s", j_str(root, "server_ip", cfg->server_ip));
    cfg->server_port = (uint16_t)j_num(root, "server_port", cfg->server_port);
    cfg->udp_port    = (uint16_t)j_num(root, "udp_port", cfg->udp_port);

    const cJSON *weather = cJSON_GetObjectItemCaseSensitive(root, "weather");
    if (cJSON_IsObject(weather)) {
        const char *city = j_str(weather, "city", "");
        if (*city && strlen(city) < sizeof(cfg->weather_city)) {
            snprintf(cfg->weather_city, sizeof(cfg->weather_city), "%s", city);
        }
        cfg->weather_lat = j_num(weather, "latitude", cfg->weather_lat);
        cfg->weather_lon = j_num(weather, "longitude", cfg->weather_lon);
    }

    const cJSON *ai = cJSON_GetObjectItemCaseSensitive(root, "ai");
    if (cJSON_IsObject(ai)) {
        snprintf(cfg->ai_api_url, sizeof(cfg->ai_api_url), "%s",
                 j_str(ai, "api_url", cfg->ai_api_url));
        snprintf(cfg->ai_api_key, sizeof(cfg->ai_api_key), "%s",
                 j_str(ai, "api_key", ""));
        snprintf(cfg->ai_model, sizeof(cfg->ai_model), "%s",
                 j_str(ai, "model", cfg->ai_model));
        snprintf(cfg->ai_system_prompt, sizeof(cfg->ai_system_prompt), "%s",
                 j_str(ai, "system_prompt", cfg->ai_system_prompt));
    }

    cJSON_Delete(root);
    LOG_I("配置加载成功: server=%s:%u, city=%s, ai_model=%s, has_key=%s",
          cfg->server_ip, cfg->server_port, cfg->weather_city, cfg->ai_model,
          (cfg->ai_api_key[0] != '\0' && strcmp(cfg->ai_api_key, "YOUR_API_KEY_HERE") != 0) ? "yes" : "no");
    return 0;
}

static const char weather_location_path[] = "data/weather_location.json";

static bool weather_location_is_valid(const weather_location_t *location)
{
    return location && location->city[0] &&
           memchr(location->city, '\0', sizeof(location->city)) &&
           location->latitude >= -90 && location->latitude <= 90 &&
           location->longitude >= -180 && location->longitude <= 180;
}

int weather_location_load(weather_location_t *location)
{
    if (!location) return -1;

    FILE *file = fopen(weather_location_path, "r");
    if (!file) return -1;

    char buf[256];
    size_t len = fread(buf, 1, sizeof(buf) - 1, file);
    bool complete = feof(file) && !ferror(file);
    fclose(file);
    if (!complete) return -1;
    buf[len] = '\0';

    cJSON *root = cJSON_ParseWithLengthOpts(buf, len + 1, NULL, 1);
    if (!root) return -1;

    weather_location_t saved = {
        .latitude = j_num(root, "latitude", 91),
        .longitude = j_num(root, "longitude", 181)
    };
    const char *city = j_str(root, "city", "");
    if (strlen(city) < sizeof(saved.city)) snprintf(saved.city, sizeof(saved.city), "%s", city);
    cJSON_Delete(root);

    if (!weather_location_is_valid(&saved)) return -1;
    *location = saved;
    return 0;
}

int weather_location_save(const weather_location_t *location)
{
    if (!weather_location_is_valid(location)) return -1;
    if (mkdir("data", 0755) != 0 && errno != EEXIST) return -1;

    cJSON *root = cJSON_CreateObject();
    if (!root) return -1;
    bool complete = cJSON_AddStringToObject(root, "city", location->city) &&
                    cJSON_AddNumberToObject(root, "latitude", location->latitude) &&
                    cJSON_AddNumberToObject(root, "longitude", location->longitude);
    char *json = complete ? cJSON_PrintUnformatted(root) : NULL;
    cJSON_Delete(root);
    if (!json) return -1;

    char tmp[] = "data/weather_location.json.XXXXXX";
    int fd = mkstemp(tmp);
    if (fd < 0) {
        cJSON_free(json);
        return -1;
    }

    FILE *file = fdopen(fd, "w");
    bool written = false;
    if (file) {
        written = fprintf(file, "%s\n", json) >= 0 && fflush(file) == 0 && fsync(fd) == 0;
        if (fclose(file) != 0) written = false;
    } else {
        close(fd);
    }
    cJSON_free(json);

    if (written && rename(tmp, weather_location_path) == 0) return 0;
    unlink(tmp);
    return -1;
}

/* =========================================================================
 * 二、辅助工具：WMO 天气码映射、HTTP chunked 解码、libcurl 封装
 * ========================================================================= */

/**
 * @brief  将 Open-Meteo WMO 国际标准天气编码映射为中文天气描述
 * @param  code  WMO 天气编码值
 * @return 静态中文天气描述字符串
 */
static const char *wmo_code_to_desc(int code)
{
    if (code == 0) return "晴";
    if (code <= 2) return "多云";
    if (code == 3) return "阴";
    if (code == 45 || code == 48) return "雾";
    if (code >= 51 && code <= 57) return "毛毛雨";
    if (code >= 61 && code <= 65) return "雨";
    if (code >= 66 && code <= 67) return "冻雨";
    if (code >= 71 && code <= 77) return "雪";
    if (code >= 80 && code <= 82) return "阵雨";
    if (code >= 85 && code <= 86) return "阵雪";
    if (code >= 95) return "雷阵雨";
    return "未知";
}

/**
 * @brief  解码 HTTP/1.1 Transfer-Encoding: chunked 分块传输响应体
 * @param  src       以 '\0' 结尾的原始 chunked 编码响应体
 * @param  dst       输出解码后纯正文的缓冲区
 * @param  dst_size  dst 缓冲区容量（字节）
 * @return 0 表示解码成功；-1 表示分块格式非法或输出缓冲区容量不足
 */
static int decode_chunked_body(const char *src, char *dst, size_t dst_size)
{
    const char *p = src; /* p: 当前解析游标指针 */
    size_t out_len = 0;  /* out_len: 已写入 dst 的累计有效字节数 */

    while (*p != '\0') {
        char *endptr = NULL;
        unsigned long chunk_size = strtoul(p, &endptr, 16); /* chunk_size: 当前分块十六进制声明长度 */
        if (endptr == p) {
            return -1;
        }
        const char *crlf = strstr(endptr, "\r\n");
        if (!crlf) {
            return -1;
        }
        p = crlf + 2;
        if (chunk_size == 0) {
            /* 遇到长度为 0 的终止块 "0\r\n\r\n"，分块解码结束 */
            break;
        }
        if (out_len + chunk_size >= dst_size) {
            return -1;
        }
        memcpy(dst + out_len, p, chunk_size);
        out_len += chunk_size;
        p += chunk_size;
        if (p[0] == '\r' && p[1] == '\n') {
            p += 2;
        }
    }
    dst[out_len] = '\0';
    return 0;
}

#ifdef IM_USE_LIBCURL
/**
 * @brief libcurl 响应体动态增长缓冲区
 */
typedef struct {
    char  *data; /* data: 堆分配的响应数据首地址，调用方负责 free */
    size_t len;  /* len: 当前已接收有效字节数（不含结尾 '\0'） */
    size_t cap;  /* cap: 当前已分配堆缓冲区总容量（字节） */
} curl_buf_t;

/**
 * @brief  libcurl 响应体写入回调，将分片数据动态追加到 curl_buf_t
 * @param  ptr       本次回调到达的数据片段首地址
 * @param  size      单个数据元素字节数
 * @param  nmemb     数据元素个数
 * @param  userdata  指向目标 curl_buf_t 的用户上下文指针
 * @return 实际消费的字节数；返回 0 会中止本次 libcurl 传输
 */
static size_t curl_write_cb(char *ptr, size_t size, size_t nmemb, void *userdata)
{
    curl_buf_t *b = (curl_buf_t *)userdata;
    size_t bytes = size * nmemb;

    if (b->len + bytes + 1 > b->cap) {
        size_t new_cap = (b->cap == 0) ? 4096 : b->cap * 2;
        while (new_cap < b->len + bytes + 1) {
            new_cap *= 2;
        }
        /* 限制单次响应体上限为 256KB，防止嵌入式端异常大包触发 OOM */
        if (new_cap > 256 * 1024) {
            return 0;
        }
        char *tmp = (char *)realloc(b->data, new_cap);
        if (!tmp) {
            return 0;
        }
        b->data = tmp;
        b->cap  = new_cap;
    }
    memcpy(b->data + b->len, ptr, bytes);
    b->len += bytes;
    b->data[b->len] = '\0';
    return bytes;
}

/**
 * @brief  使用 libcurl 发送带 Bearer 鉴权的 HTTPS POST JSON 请求
 * @param  url        目标接口 URL
 * @param  api_key    Bearer Token 鉴权密钥
 * @param  req_json   序列化后的 JSON 请求体字符串
 * @param  out_buf    输出响应缓冲区（成功时由调用方负责释放 out_buf->data）
 * @param  http_code  可选输出 HTTP 状态码指针，可为 NULL
 * @return 0 表示传输完成；-1 表示初始化或请求执行失败
 */
static int curl_post_json(const char *url, const char *api_key, const char *req_json,
                          curl_buf_t *out_buf, long *http_code)
{
    memset(out_buf, 0, sizeof(*out_buf));
    if (http_code) {
        *http_code = 0;
    }

    CURL *curl = curl_easy_init();
    if (!curl) {
        return -1;
    }

    char auth_hdr[320]; /* auth_hdr: HTTP Authorization 鉴权请求头缓冲 */
    snprintf(auth_hdr, sizeof(auth_hdr), "Authorization: Bearer %s", api_key);

    struct curl_slist *headers = NULL; /* headers: libcurl 自定义 HTTP 请求头链表 */
    headers = curl_slist_append(headers, "Content-Type: application/json");
    headers = curl_slist_append(headers, auth_hdr);

    curl_easy_setopt(curl, CURLOPT_URL, url);
    curl_easy_setopt(curl, CURLOPT_POST, 1L);
    curl_easy_setopt(curl, CURLOPT_HTTPHEADER, headers);
    curl_easy_setopt(curl, CURLOPT_POSTFIELDS, req_json);
    curl_easy_setopt(curl, CURLOPT_CONNECTTIMEOUT, 5L);
    curl_easy_setopt(curl, CURLOPT_TIMEOUT, 20L);
    curl_easy_setopt(curl, CURLOPT_WRITEFUNCTION, curl_write_cb);
    curl_easy_setopt(curl, CURLOPT_WRITEDATA, out_buf);

    /* 在裁剪根文件系统环境中支持通过环境变量 IM_CA_BUNDLE 指定 CA 证书路径 */
    const char *ca_path = getenv("IM_CA_BUNDLE");
    if (ca_path && ca_path[0] != '\0') {
        curl_easy_setopt(curl, CURLOPT_CAINFO, ca_path);
    }

    CURLcode res = curl_easy_perform(curl);
    if (res == CURLE_OK && http_code) {
        curl_easy_getinfo(curl, CURLINFO_RESPONSE_CODE, http_code);
    }

    curl_slist_free_all(headers);
    curl_easy_cleanup(curl);

    if (res != CURLE_OK) {
        LOG_E("[AI] libcurl 请求失败: %s", curl_easy_strerror(res));
        free(out_buf->data);
        out_buf->data = NULL;
        return -1;
    }
    return 0;
}
#endif /* IM_USE_LIBCURL */

/* =========================================================================
 * 三、AI 多轮对话历史缓存
 * ========================================================================= */

/* MAX_AI_HISTORY: 历史滑动窗口最大消息条数（10 条对应 5 轮 user + assistant 问答） */
#define MAX_AI_HISTORY 10

/**
 * @brief 单条 AI 对话历史记录
 */
typedef struct {
    char role[16];      /* role: 消息角色标识，取值为 "user" 或 "assistant" */
    char content[1024]; /* content: 对话消息正文（UTF-8） */
} ai_turn_t;

/* AI 对话上下文全局缓存及并发保护锁 */
static ai_turn_t       g_ai_history[MAX_AI_HISTORY];              /* g_ai_history: 多轮对话滑动窗口数组 */
static int             g_ai_history_cnt = 0;                      /* g_ai_history_cnt: 当前有效历史消息条数，取值 0~MAX_AI_HISTORY */
static pthread_mutex_t g_ai_hist_mutex  = PTHREAD_MUTEX_INITIALIZER; /* g_ai_hist_mutex: 保护 g_ai_history 与 g_ai_history_cnt 的互斥锁 */

/**
 * @brief  向 AI 多轮对话滑动窗口追加一条消息，满窗时淘汰最早记录（线程安全）
 * @param  role     消息角色（"user" 或 "assistant"）
 * @param  content  消息正文内容
 */
static void ai_history_push(const char *role, const char *content)
{
    pthread_mutex_lock(&g_ai_hist_mutex);
    if (g_ai_history_cnt >= MAX_AI_HISTORY) {
        /* 窗口已满时前移数组元素，淘汰最早的一条历史消息 */
        memmove(&g_ai_history[0], &g_ai_history[1],
                sizeof(ai_turn_t) * (MAX_AI_HISTORY - 1));
        g_ai_history_cnt = MAX_AI_HISTORY - 1;
    }
    snprintf(g_ai_history[g_ai_history_cnt].role,
             sizeof(g_ai_history[g_ai_history_cnt].role), "%s", role);
    snprintf(g_ai_history[g_ai_history_cnt].content,
             sizeof(g_ai_history[g_ai_history_cnt].content), "%s", content);
    g_ai_history_cnt++;
    pthread_mutex_unlock(&g_ai_hist_mutex);
}

/**
 * @brief  清空 AI 多轮对话历史缓存（线程安全）
 */
void http_ai_clear_history(void)
{
    pthread_mutex_lock(&g_ai_hist_mutex);
    g_ai_history_cnt = 0;
    pthread_mutex_unlock(&g_ai_hist_mutex);
}

/* =========================================================================
 * 四、原生 DNS/HTTP 天气请求与大模型同步调用实现
 * ========================================================================= */

/**
 * @brief  使用原生 UDP DNS 协议 (RFC 1035) 查询域名的 IPv4 A 记录
 * @details 在 RK3568 全静态链接 (-static) 构建下规避 glibc getaddrinfo 动态加载
 *          libnss_dns.so 的兼容性问题，且不依赖 /etc/resolv.conf 配置。
 * @param  host      待解析域名或 IPv4 点分十进制字符串
 * @param  dns_ip    上游公共 DNS 服务器 IPv4 地址（UDP 53 端口）
 * @param  out_addr  输出解析得到的网络字节序 IPv4 地址
 * @return 0 表示解析成功；-1 表示报文构造失败、收发超时或未找到有效 A 记录
 */
static int resolve_ipv4_via_udp_dns(const char *host, const char *dns_ip, struct in_addr *out_addr)
{
    if (inet_pton(AF_INET, host, out_addr) == 1) {
        return 0;
    }

    uint8_t pkt[512]; /* pkt: RFC 1035 标准 UDP DNS 查询报文缓冲区 */
    memset(pkt, 0, sizeof(pkt));
    /* 12 字节 DNS 头部：事务 ID=0x3568，标志位=0x0100 (标准递归查询)，问题数 QDCOUNT=1 */
    pkt[0] = 0x35; pkt[1] = 0x68;
    pkt[2] = 0x01; pkt[3] = 0x00;
    pkt[4] = 0x00; pkt[5] = 0x01;

    /* 按 DNS 标签长度前缀格式编码 QNAME（如 "api.open-meteo.com" -> \3api\10open-meteo\3com\0） */
    size_t pos = 12; /* pos: 查询报文写入偏移量 */
    const char *p = host;
    while (*p != '\0') {
        const char *dot = strchr(p, '.');
        size_t seg_len = dot ? (size_t)(dot - p) : strlen(p);
        if (seg_len == 0 || seg_len > 63 || pos + 1 + seg_len + 6 >= sizeof(pkt)) {
            return -1;
        }
        pkt[pos++] = (uint8_t)seg_len;
        memcpy(pkt + pos, p, seg_len);
        pos += seg_len;
        if (!dot) break;
        p = dot + 1;
    }
    pkt[pos++] = 0x00;                     /* QNAME 终止字节 */
    pkt[pos++] = 0x00; pkt[pos++] = 0x01;  /* QTYPE = A (1) */
    pkt[pos++] = 0x00; pkt[pos++] = 0x01;  /* QCLASS = IN (1) */

    int fd = socket(AF_INET, SOCK_DGRAM, 0);
    if (fd < 0) return -1;

    /* 配置 4 秒收发超时，防止 DNS 不可达时长期阻塞 */
    struct timeval tv = { .tv_sec = 4, .tv_usec = 0 };
    setsockopt(fd, SOL_SOCKET, SO_RCVTIMEO, &tv, sizeof(tv));
    setsockopt(fd, SOL_SOCKET, SO_SNDTIMEO, &tv, sizeof(tv));

    struct sockaddr_in dns; /* dns: 上游 DNS 服务器套接字地址 */
    memset(&dns, 0, sizeof(dns));
    dns.sin_family = AF_INET;
    dns.sin_port   = htons(53);
    inet_pton(AF_INET, dns_ip, &dns.sin_addr);

    if (sendto(fd, pkt, pos, 0, (struct sockaddr *)&dns, sizeof(dns)) < 0) {
        close(fd);
        return -1;
    }

    uint8_t rsp[512]; /* rsp: DNS 应答报文接收缓冲区 */
    ssize_t n = recvfrom(fd, rsp, sizeof(rsp), 0, NULL, NULL);
    close(fd);
    if (n < 12 || rsp[0] != 0x35 || rsp[1] != 0x68) {
        return -1;
    }

    uint16_t ancount = (uint16_t)((rsp[6] << 8) | rsp[7]); /* ancount: 应答记录总数 (大端转主机字节序) */
    if (ancount == 0) return -1;

    /* 跳过响应报文中的 Question 区域 */
    size_t idx = 12; /* idx: 应答报文解析偏移量 */
    while (idx < (size_t)n && rsp[idx] != 0) {
        idx += 1 + rsp[idx];
    }
    idx += 5; /* 跳过终止符 0x00 及 QTYPE(2) + QCLASS(2) */

    /* 遍历 Answer 区域，提取首条 TYPE=A (0x0001) 且 RDLENGTH=4 的 IPv4 记录 */
    for (uint16_t i = 0; i < ancount && idx + 12 <= (size_t)n; i++) {
        if ((rsp[idx] & 0xC0) == 0xC0) {
            idx += 2; /* 名称采用 2 字节压缩指针表示 */
        } else {
            while (idx < (size_t)n && rsp[idx] != 0) {
                idx += 1 + rsp[idx];
            }
            idx += 1;
        }
        if (idx + 10 > (size_t)n) break;
        uint16_t rtype  = (uint16_t)((rsp[idx] << 8) | rsp[idx + 1]);
        uint16_t rdlen  = (uint16_t)((rsp[idx + 8] << 8) | rsp[idx + 9]);
        idx += 10;
        if (idx + rdlen > (size_t)n) break;
        if (rtype == 1 && rdlen == 4) {
            memcpy(&out_addr->s_addr, rsp + idx, 4);
            return 0;
        }
        idx += rdlen;
    }
    return -1;
}

/**
 * @brief  通过原生 TCP Socket 发送 HTTP/1.1 GET 请求并提取解码后的纯响应体
 * @param  host       目标主机域名或 IPv4 字符串
 * @param  port       目标端口字符串（如 "80"）
 * @param  path       请求 URI 路径及查询参数
 * @param  out_body   输出纯响应体缓冲区（已剥离 HTTP 头并兼容 chunked 解码）
 * @param  body_size  out_body 缓冲区容量（字节）
 * @return 0 表示收到 HTTP 200 响应并成功提取响应体；-1 表示解析、连接、收发或解码失败
 */
static int http_raw_get(const char *host, const char *port, const char *path,
                        char *out_body, size_t body_size)
{
    if (!host || !port || !path || !out_body || body_size == 0) {
        return -1;
    }

    /* 1. 解析目标主机 IPv4 地址 */
    struct sockaddr_in srv; /* srv: 目标 HTTP 服务器地址结构体 */
    memset(&srv, 0, sizeof(srv));
    srv.sin_family = AF_INET;
    srv.sin_port   = htons((uint16_t)atoi(port));

#if defined(IM_TARGET_RK3568)
    /* RK3568 静态链接版本直连公共 DNS (主 223.5.5.5，备 114.114.114.114)，消除 NSS 动态库依赖 */
    if (resolve_ipv4_via_udp_dns(host, "223.5.5.5", &srv.sin_addr) != 0 &&
        resolve_ipv4_via_udp_dns(host, "114.114.114.114", &srv.sin_addr) != 0) {
        LOG_E("[HTTP] 原生 UDP DNS 解析失败: %s", host);
        return -1;
    }
#else
    (void)resolve_ipv4_via_udp_dns;
    struct addrinfo hints;
    memset(&hints, 0, sizeof(hints));
    hints.ai_family   = AF_INET;
    hints.ai_socktype = SOCK_STREAM;

    struct addrinfo *res = NULL;
    if (getaddrinfo(host, port, &hints, &res) != 0) {
        LOG_E("[HTTP] DNS 解析失败: %s", host);
        return -1;
    }
    srv.sin_addr = ((struct sockaddr_in *)res->ai_addr)->sin_addr;
    freeaddrinfo(res);
#endif

    int sock = socket(AF_INET, SOCK_STREAM, 0);
    if (sock < 0) {
        return -1;
    }

    /* 设置 8 秒收发超时，避免断网或对端无响应导致工作线程永久挂起 */
    struct timeval tv = { .tv_sec = 8, .tv_usec = 0 };
    setsockopt(sock, SOL_SOCKET, SO_RCVTIMEO, &tv, sizeof(tv));
    setsockopt(sock, SOL_SOCKET, SO_SNDTIMEO, &tv, sizeof(tv));

    int rc = connect(sock, (struct sockaddr *)&srv, sizeof(srv));
    if (rc < 0) {
        LOG_E("[HTTP] connect(%s:%s) 失败: %s", host, port, strerror(errno));
        close(sock);
        return -1;
    }

    /* 2. 构造 HTTP/1.1 GET 请求报文，使用 Connection: close 使对端发送完毕后主动关闭连接 */
    char req[1024]; /* req: HTTP/1.1 GET 请求报文缓冲区 */
    int req_len = snprintf(req, sizeof(req),
                           "GET %s HTTP/1.1\r\n"
                           "Host: %s\r\n"
                           "User-Agent: RK3568-SmartIM/1.0\r\n"
                           "Accept: application/json\r\n"
                           "Connection: close\r\n"
                           "\r\n",
                           path, host);
    if (req_len <= 0 || (size_t)req_len >= sizeof(req)) {
        close(sock);
        return -1;
    }

    /* 3. 循环发送完整请求报文 */
    size_t sent = 0; /* sent: 已发送请求字节数 */
    while (sent < (size_t)req_len) {
        ssize_t n = send(sock, req + sent, (size_t)req_len - sent, MSG_NOSIGNAL);
        if (n <= 0) {
            if (n < 0 && errno == EINTR) {
                continue;
            }
            close(sock);
            return -1;
        }
        sent += (size_t)n;
    }

    /* 4. 循环读取完整 HTTP 响应直至对端关闭连接 (recv 返回 0) */
    char raw[32768]; /* raw: 完整 HTTP 原始响应报文缓冲区（含响应头与响应体） */
    size_t total = 0; /* total: 已接收累计字节数 */
    while (total < sizeof(raw) - 1) {
        ssize_t n = recv(sock, raw + total, sizeof(raw) - 1 - total, 0);
        if (n > 0) {
            total += (size_t)n;
        } else if (n == 0) {
            /* 对端响应 Connection: close 已关闭写端，完整响应接收完毕 */
            break;
        } else {
            if (errno == EINTR) {
                continue;
            }
            LOG_E("[HTTP] recv 失败: %s", strerror(errno));
            close(sock);
            return -1;
        }
    }
    close(sock);
    raw[total] = '\0';

    /* 5. 以空行 "\r\n\r\n" 切分 HTTP 响应头与响应体 */
    char *sep = strstr(raw, "\r\n\r\n");
    if (!sep) {
        LOG_E("[HTTP] 响应格式非法，未找到头部结束符");
        return -1;
    }
    *sep = '\0';
    char *body = sep + 4; /* body: 跳过 4 字节空行分隔符后的响应体起始地址 */

    /* 校验 HTTP 状态行是否为 200 OK */
    if (strstr(raw, " 200 ") == NULL) {
        LOG_E("[HTTP] 非 200 响应头: %.120s", raw);
        return -1;
    }

    /* 若响应头采用 chunked 分块传输编码则执行解码，否则直接拷贝响应体 */
    if (strstr(raw, "Transfer-Encoding: chunked") != NULL ||
        strstr(raw, "transfer-encoding: chunked") != NULL) {
        return decode_chunked_body(body, out_body, body_size);
    }

    snprintf(out_body, body_size, "%s", body);
    return 0;
}

/**
 * @brief  解析 Open-Meteo 实时天气 JSON 响应体并填充 weather_info_t
 * @param  json_body  JSON 格式响应正文字符串
 * @param  out        输出天气信息结构体指针
 * @return 0 表示解析成功并置位 out->ok；-1 表示 JSON 语法错误或缺少 current 对象
 */
static int parse_weather_json(const char *json_body, weather_info_t *out)
{
    cJSON *root = cJSON_Parse(json_body);
    if (!root) {
        return -1;
    }

    const cJSON *cur = cJSON_GetObjectItemCaseSensitive(root, "current");
    if (!cJSON_IsObject(cur)) {
        cJSON_Delete(root);
        return -1;
    }

    out->temperature_c  = j_num(cur, "temperature_2m", 0.0);
    out->humidity       = (int)j_num(cur, "relative_humidity_2m", 0);
    out->wind_speed_kmh = j_num(cur, "wind_speed_10m", 0.0);
    int code            = (int)j_num(cur, "weather_code", -1);
    snprintf(out->desc, sizeof(out->desc), "%s", wmo_code_to_desc(code));
    snprintf(out->update_time, sizeof(out->update_time), "%s", j_str(cur, "time", ""));
    out->ok = true;

    cJSON_Delete(root);
    return 0;
}

/**
 * @brief  同步向 Open-Meteo 拉取配置经纬度的实时天气数据
 * @param  cfg  客户端运行配置指针（提供城市名称及经纬度）
 * @param  out  输出天气结果结构体指针
 * @return 0 表示成功；-1 表示参数非法、HTTP 请求失败或 JSON 解析失败
 */
static int http_fetch_weather_at(const weather_location_t *location, weather_info_t *out)
{
    if (!location || !out) {
        return -1;
    }
    memset(out, 0, sizeof(*out));
    snprintf(out->city, sizeof(out->city), "%s", location->city);

    char path[256]; /* path: Open-Meteo 实时天气查询 URI 路径缓冲 */
    snprintf(path, sizeof(path),
             "/v1/forecast?latitude=%.4f&longitude=%.4f"
             "&current=temperature_2m,relative_humidity_2m,weather_code,wind_speed_10m"
             "&timezone=Asia%%2FShanghai",
             location->latitude, location->longitude);

    char body[16384]; /* body: 解码后的 HTTP 响应正文缓冲 */
    if (http_raw_get("api.open-meteo.com", "80", path, body, sizeof(body)) != 0) {
        snprintf(out->error_msg, sizeof(out->error_msg), "HTTP 原生请求天气失败");
        LOG_E("[Weather] %s", out->error_msg);
        return -1;
    }

    if (parse_weather_json(body, out) != 0) {
        snprintf(out->error_msg, sizeof(out->error_msg), "解析天气 JSON 失败");
        LOG_E("[Weather] %s (raw=%s)", out->error_msg, body);
        return -1;
    }

    LOG_I("[Weather] %s: %s, %.1f℃, 湿度 %d%%, 风速 %.1f km/h (%s)",
          out->city, out->desc, out->temperature_c, out->humidity,
          out->wind_speed_kmh, out->update_time);
    return 0;
}

int http_fetch_weather_sync(const app_config_t *cfg, weather_info_t *out)
{
    if (!cfg || !out) return -1;
    weather_location_t location = {
        .latitude = cfg->weather_lat,
        .longitude = cfg->weather_lon
    };
    snprintf(location.city, sizeof(location.city), "%s", cfg->weather_city);
    return http_fetch_weather_at(&location, out);
}

#ifdef IM_USE_LIBCURL
/**
 * @brief  向 OpenAI 兼容请求体的 messages 数组追加一条 {role, content} 消息对象
 * @param  msgs_arr  目标 cJSON 数组对象
 * @param  role      消息角色（"system"、"user" 或 "assistant"）
 * @param  content   消息正文文本
 */
static void append_ai_message(cJSON *msgs_arr, const char *role, const char *content)
{
    cJSON *item = cJSON_CreateObject();
    cJSON_AddStringToObject(item, "role", role);
    cJSON_AddStringToObject(item, "content", content);
    cJSON_AddItemToArray(msgs_arr, item);
}

/**
 * @brief  通过 libcurl 同步调用 OpenAI 兼容大模型接口并更新本地多轮历史窗口
 * @param  cfg        客户端运行配置指针（提供 API URL、密钥、模型名及系统提示词）
 * @param  user_msg   本轮用户提问内容
 * @param  out_reply  输出模型回复或错误提示的缓冲区
 * @param  out_size   out_reply 缓冲区容量（字节）
 * @return 0 表示调用成功；-1 表示参数非法、密钥未配置、网络错误或响应字段缺失
 */
int http_ask_ai_sync(const app_config_t *cfg, const char *user_msg,
                     char *out_reply, size_t out_size)
{
    if (!cfg || !user_msg || user_msg[0] == '\0' || !out_reply || out_size == 0) {
        return -1;
    }

    /* 1. 校验 API Key 是否已有效配置 */
    if (cfg->ai_api_key[0] == '\0' ||
        strcmp(cfg->ai_api_key, "YOUR_API_KEY_HERE") == 0) {
        snprintf(out_reply, out_size,
                 "尚未配置大模型 API Key，请在 client/config.json 的 ai.api_key 中填入密钥后再试。");
        return -1;
    }

    /* 2. 组装 OpenAI 兼容多轮请求体 {model, messages: [system, history..., user]} */
    cJSON *root = cJSON_CreateObject();
    cJSON *msgs = cJSON_CreateArray();
    if (!root || !msgs) {
        cJSON_Delete(root);
        cJSON_Delete(msgs);
        return -1;
    }

    cJSON_AddStringToObject(root, "model", cfg->ai_model);
    append_ai_message(msgs, "system", cfg->ai_system_prompt);

    /* 在锁保护下快照历史多轮对话并拼接到 messages 数组 */
    pthread_mutex_lock(&g_ai_hist_mutex);
    for (int i = 0; i < g_ai_history_cnt; i++) {
        append_ai_message(msgs, g_ai_history[i].role, g_ai_history[i].content);
    }
    pthread_mutex_unlock(&g_ai_hist_mutex);

    append_ai_message(msgs, "user", user_msg);
    cJSON_AddItemToObject(root, "messages", msgs);

    char *req_json = cJSON_PrintUnformatted(root); /* req_json: 序列化后的请求 JSON 字符串 */
    cJSON_Delete(root);
    if (!req_json) {
        snprintf(out_reply, out_size, "序列化 AI 请求 JSON 失败");
        return -1;
    }

    /* 3. 发送 HTTPS POST 请求并立即释放序列化请求体 */
    curl_buf_t resp;     /* resp: libcurl 动态接收的原始响应体 */
    long http_code = 0;  /* http_code: 服务端返回的 HTTP 状态码 */
    int rc = curl_post_json(cfg->ai_api_url, cfg->ai_api_key, req_json, &resp, &http_code);
    free(req_json);

    if (rc != 0 || !resp.data) {
        snprintf(out_reply, out_size, "连接 AI 接口超时或网络异常，请检查网络与 API URL");
        return -1;
    }

    if (http_code != 200) {
        LOG_E("[AI] HTTP 状态码=%ld, 响应=%s", http_code, resp.data);
        snprintf(out_reply, out_size, "AI 服务返回错误 (HTTP %ld)，请检查 API Key 与模型名", http_code);
        free(resp.data);
        return -1;
    }

    /* 4. 逐层判空解析 choices[0].message.content 字段 */
    cJSON *rsp = cJSON_Parse(resp.data);
    free(resp.data);
    if (!rsp) {
        snprintf(out_reply, out_size, "解析 AI 响应 JSON 失败");
        return -1;
    }

    const cJSON *choices = cJSON_GetObjectItemCaseSensitive(rsp, "choices");
    const cJSON *first   = cJSON_IsArray(choices) ? cJSON_GetArrayItem(choices, 0) : NULL;
    const cJSON *message = cJSON_IsObject(first)  ? cJSON_GetObjectItemCaseSensitive(first, "message") : NULL;
    const char  *content = cJSON_IsObject(message) ? j_str(message, "content", NULL) : NULL;

    if (!content) {
        LOG_E("[AI] 响应中缺少 choices[0].message.content 字段");
        snprintf(out_reply, out_size, "AI 返回格式异常，未找到回复文本");
        cJSON_Delete(rsp);
        return -1;
    }

    snprintf(out_reply, out_size, "%s", content);

    /* 5. 将本轮有效问答写入滑动窗口，维持后续多轮对话上下文 */
    ai_history_push("user", user_msg);
    ai_history_push("assistant", content);

    cJSON_Delete(rsp);
    return 0;
}
#else
/**
 * @brief  无 libcurl 静态构建下的 AI 同步调用桩实现（提示由服务端代理执行）
 * @param  cfg        未使用
 * @param  user_msg   未使用
 * @param  out_reply  输出提示信息的缓冲区
 * @param  out_size   out_reply 缓冲区容量（字节）
 * @return 恒返回 -1
 */
int http_ask_ai_sync(const app_config_t *cfg, const char *user_msg,
                     char *out_reply, size_t out_size)
{
    (void)cfg;
    (void)user_msg;
    (void)ai_history_push;
    if (out_reply && out_size > 0) {
        snprintf(out_reply, out_size, "当前为静态无 libcurl 构建，AI 请求将通过服务端代理执行");
    }
    return -1;
}
#endif /* IM_USE_LIBCURL */

/* =========================================================================
 * 五、异步工作线程任务队列（生产者-消费者模型）
 * ========================================================================= */

/* HTTP_TASK_QUEUE_CAP: 异步 HTTP 任务环形队列最大槽位数 */
#define HTTP_TASK_QUEUE_CAP 16

/**
 * @brief 异步 HTTP 工作任务类型枚举
 */
typedef enum {
    HTTP_TASK_WEATHER = 1, /* HTTP_TASK_WEATHER: 实时天气拉取任务 */
    HTTP_TASK_AI      = 2  /* HTTP_TASK_AI: 大模型 AI 对话任务 */
} http_task_type_t;

/**
 * @brief 异步 HTTP 任务描述结构体
 */
typedef struct {
    http_task_type_t type;         /* type: 任务类型（天气查询或 AI 对话） */
    bool             has_weather_location;
    weather_location_t weather_location;
    char             prompt[1024]; /* prompt: 用户提问文本，仅 HTTP_TASK_AI 任务有效 */
    weather_cb_t     weather_cb;   /* weather_cb: 天气任务完成回调指针 */
    ai_reply_cb_t    ai_cb;        /* ai_cb: AI 任务完成回调指针 */
    void            *user_data;    /* user_data: 透传给回调函数的调用方上下文指针 */
} http_task_t;

/* 异步工作线程任务队列与同步原语 */
static app_config_t    g_svc_cfg;                                  /* g_svc_cfg: 服务启动时拷贝保存的运行配置副本 */
static http_task_t     g_task_q[HTTP_TASK_QUEUE_CAP];              /* g_task_q: 固定容量环形任务队列数组 */
static int             g_q_head         = 0;                       /* g_q_head: 队头出队索引，取值 0~(HTTP_TASK_QUEUE_CAP - 1) */
static int             g_q_tail         = 0;                       /* g_q_tail: 队尾入队索引，取值 0~(HTTP_TASK_QUEUE_CAP - 1) */
static int             g_q_count        = 0;                       /* g_q_count: 队列当前待处理任务数，取值 0~HTTP_TASK_QUEUE_CAP */
static bool            g_worker_running = false;                   /* g_worker_running: 工作线程运行标志，停止时置为 false */
static pthread_t       g_worker_tid;                               /* g_worker_tid: HTTP 后台工作线程句柄 */
static pthread_mutex_t g_q_mutex        = PTHREAD_MUTEX_INITIALIZER; /* g_q_mutex: 保护任务队列及运行状态的互斥锁 */
static pthread_cond_t  g_q_cond         = PTHREAD_COND_INITIALIZER;  /* g_q_cond: 任务入队及服务停止通知条件变量 */

/**
 * @brief  将异步 HTTP 任务线程安全地压入环形队列并唤醒后台工作线程
 * @param  task  待入队的任务结构体指针
 * @return 0 表示入队成功；-1 表示服务未运行或任务队列已满
 */
static int enqueue_task(const http_task_t *task)
{
    pthread_mutex_lock(&g_q_mutex);

    if(!g_worker_running) {
        pthread_mutex_unlock(&g_q_mutex);
        return -1;
    }

    if (task->has_weather_location) {
        for (int i = 0; i < g_q_count; i++) {
            http_task_t *queued = &g_task_q[(g_q_head + i) % HTTP_TASK_QUEUE_CAP];
            if (queued->has_weather_location && queued->weather_cb == task->weather_cb) {
                *queued = *task;
                pthread_mutex_unlock(&g_q_mutex);
                return 0;
            }
        }
    }

    if (g_q_count == HTTP_TASK_QUEUE_CAP) {
        pthread_mutex_unlock(&g_q_mutex);
        return -1;
    }

    g_task_q[g_q_tail] = *task;
    g_q_tail = (g_q_tail + 1) % HTTP_TASK_QUEUE_CAP;
    g_q_count++;

    pthread_cond_signal(&g_q_cond);
    pthread_mutex_unlock(&g_q_mutex);
    return 0;
}

/**
 * @brief  HTTP 异步后台工作线程入口函数，按序消费队列中的天气及 AI 网络任务
 * @param  arg  未使用线程参数
 * @return 恒返回 NULL
 */
static void *http_worker_thread(void *arg)
{
    (void)arg;
    while(1) {
        pthread_mutex_lock(&g_q_mutex);
        /* 使用 while 循环重新校验队列条件，规避 pthread_cond_wait 虚假唤醒 */
        while(g_q_count == 0 && g_worker_running) {
            pthread_cond_wait(&g_q_cond, &g_q_mutex);
        }
        /* 仅当收到停止标志且积压任务全部排空时退出循环 */
        if(!g_worker_running && g_q_count == 0) {
            pthread_mutex_unlock(&g_q_mutex);
            break;
        }

        http_task_t task = g_task_q[g_q_head]; /* task: 出队拷贝的本地任务副本 */
        g_q_head = (g_q_head + 1) % HTTP_TASK_QUEUE_CAP;
        g_q_count--;

        /* 出队完成后立刻释放队列锁，避免持锁执行耗时网络 IO 阻塞生产者入队 */
        pthread_mutex_unlock(&g_q_mutex);

        if(task.type == HTTP_TASK_WEATHER) {
            weather_info_t info;
            if (task.has_weather_location) {
                http_fetch_weather_at(&task.weather_location, &info);
            } else {
                http_fetch_weather_sync(&g_svc_cfg, &info);
            }
            if(task.weather_cb) {
                task.weather_cb(&info, task.user_data);
            }
        } else if(task.type == HTTP_TASK_AI) {
            char reply[2048];
            int rc = http_ask_ai_sync(&g_svc_cfg, task.prompt, reply, sizeof(reply));
            if(task.ai_cb) {
                task.ai_cb(rc == 0, reply, task.user_data);
            }
        }
    }
    return NULL;
}

/**
 * @brief  初始化任务队列、libcurl 全局环境并启动 HTTP 异步工作线程
 * @param  cfg  客户端运行配置指针（内部按值保存副本）
 * @return 0 表示启动成功或已在运行；-1 表示参数非法或线程创建失败
 */
int http_service_start(const app_config_t *cfg)
{
    if (!cfg) {
        return -1;
    }

    pthread_mutex_lock(&g_q_mutex);
    if (g_worker_running) {
        pthread_mutex_unlock(&g_q_mutex);
        return 0;
    }
    g_svc_cfg        = *cfg;
    g_q_head         = 0;
    g_q_tail         = 0;
    g_q_count        = 0;
    g_worker_running = true;
    pthread_mutex_unlock(&g_q_mutex);

#ifdef IM_USE_LIBCURL
    curl_global_init(CURL_GLOBAL_DEFAULT);
#endif

    if (pthread_create(&g_worker_tid, NULL, http_worker_thread, NULL) != 0) {
        LOG_E("[HTTP Worker] 创建异步线程失败");
        pthread_mutex_lock(&g_q_mutex);
        g_worker_running = false;
        pthread_mutex_unlock(&g_q_mutex);
        return -1;
    }
    return 0;
}

/**
 * @brief  通知 HTTP 异步工作线程退出，唤醒条件等待并阻塞回收线程与 libcurl 资源
 */
void http_service_stop(void)
{
    pthread_mutex_lock(&g_q_mutex);
    if(!g_worker_running) {
        pthread_mutex_unlock(&g_q_mutex);
        return;
    }
    g_worker_running = false;
    /* 广播条件变量以唤醒处于休眠状态的工作线程，防止 pthread_join 死锁 */
    pthread_cond_broadcast(&g_q_cond);
    pthread_mutex_unlock(&g_q_mutex);
    pthread_join(g_worker_tid, NULL);
#ifdef IM_USE_LIBCURL
    curl_global_cleanup();
#endif
    LOG_I("[HTTP Worke]异步工作线程已经安全退出");
}

/**
 * @brief  构造并投递异步实时天气拉取任务
 * @param  cb         天气查询完成后的回调函数指针，可为 NULL
 * @param  user_data  透传给回调函数的用户上下文指针
 * @return 0 表示入队成功；-1 表示服务未运行或任务队列已满
 */
int http_service_request_weather_async(weather_cb_t cb, void *user_data)
{
    http_task_t task;
    memset(&task, 0, sizeof(task));
    task.type       = HTTP_TASK_WEATHER;
    task.weather_cb = cb;
    task.user_data  = user_data;
    return enqueue_task(&task);
}

int http_service_request_weather_at_async(const weather_location_t *location,
                                          weather_cb_t cb, void *user_data)
{
    if (!weather_location_is_valid(location) || !cb) return -1;

    http_task_t task = {
        .type = HTTP_TASK_WEATHER,
        .has_weather_location = true,
        .weather_location = *location,
        .weather_cb = cb,
        .user_data = user_data
    };
    return enqueue_task(&task);
}

/**
 * @brief  构造并投递异步大模型 AI 问答任务
 * @param  user_msg   用户提问文本（非空）
 * @param  cb         AI 响应完成后的回调函数指针，可为 NULL
 * @param  user_data  透传给回调函数的用户上下文指针
 * @return 0 表示入队成功；-1 表示参数非法、服务未运行或任务队列已满
 */
int http_service_ask_ai_async(const char *user_msg, ai_reply_cb_t cb, void *user_data)
{
    if (!user_msg || user_msg[0] == '\0') {
        return -1;
    }
    http_task_t task;
    memset(&task, 0, sizeof(task));
    task.type      = HTTP_TASK_AI;
    task.ai_cb     = cb;
    task.user_data = user_data;
    snprintf(task.prompt, sizeof(task.prompt), "%s", user_msg);
    return enqueue_task(&task);
}
