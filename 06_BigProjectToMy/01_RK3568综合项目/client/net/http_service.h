/**
 * @file    http_service.h
 * @brief   客户端配置加载、HTTP 天气查询与大模型 AI 对话服务接口声明
 * @details 提供同步网络请求接口及基于生产者-消费者模型的异步工作线程接口，避免网络 IO 阻塞 UI 主线程。
 */

#ifndef __HTTP_SERVICE_H__
#define __HTTP_SERVICE_H__

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

/**
 * @brief 客户端外部运行配置（从 JSON 配置文件加载）
 */
typedef struct {
    char     server_ip[64];         /* server_ip: IM 服务端 IPv4 地址字符串 */
    uint16_t server_port;           /* server_port: IM 服务端 TCP 监听端口，主机字节序 */
    uint16_t udp_port;              /* udp_port: 本地 UDP P2P 优先监听端口，主机字节序 */

    char     weather_city[32];      /* weather_city: 天气查询城市名称（UTF-8） */
    double   weather_lat;           /* weather_lat: 天气查询纬度，单位度（北纬为正） */
    double   weather_lon;           /* weather_lon: 天气查询经度，单位度（东经为正） */

    char     ai_api_url[256];       /* ai_api_url: OpenAI 兼容大模型接口 URL */
    char     ai_api_key[256];       /* ai_api_key: 大模型接口鉴权密钥（Bearer Token） */
    char     ai_model[64];          /* ai_model: 大模型名称标识 */
    char     ai_system_prompt[256]; /* ai_system_prompt: 大模型系统角色设定提示词 */
} app_config_t;

typedef struct {
    char city[32];
    double latitude;
    double longitude;
} weather_location_t;

/* 用户的天气位置单独保存，加载失败时保留调用方给出的默认值。 */
int weather_location_load(weather_location_t *location);
int weather_location_save(const weather_location_t *location);

/**
 * @brief 解析后的实时天气信息
 */
typedef struct {
    bool   ok;              /* ok: 数据是否有效，true 表示拉取并解析成功 */
    char   city[32];        /* city: 城市名称 */
    char   desc[32];        /* desc: 天气中文描述（如 "晴"、"多云"、"雨"） */
    double temperature_c;   /* temperature_c: 当前实时温度，单位摄氏度 (℃) */
    int    humidity;        /* humidity: 当前相对湿度，取值 0~100，单位 % */
    double wind_speed_kmh;  /* wind_speed_kmh: 当前风速，单位 km/h */
    char   update_time[32]; /* update_time: 接口返回的观测时间字符串 */
    char   error_msg[128];  /* error_msg: 请求或解析失败时的错误描述 */
} weather_info_t;

/**
 * @brief  从指定路径读取并解析 JSON 配置文件到配置结构体
 * @param  path  配置文件路径
 * @param  cfg   输出配置结构体指针；解析失败时仍会填充默认安全配置
 * @return 0 表示加载并解析成功；-1 表示打开、读取或解析失败
 */
int app_config_load(const char *path, app_config_t *cfg);

/* =========================================================================
 * 同步请求接口
 * ========================================================================= */

/**
 * @brief  通过原生 TCP Socket 发送 HTTP/1.1 GET 请求同步拉取实时天气
 * @param  cfg  客户端配置指针（提供城市及经纬度）
 * @param  out  输出天气信息结构体指针
 * @return 0 表示拉取并解析成功（out->ok 为 true）；-1 表示失败（原因写入 out->error_msg）
 */
int http_fetch_weather_sync(const app_config_t *cfg, weather_info_t *out);

/**
 * @brief  同步调用 OpenAI 兼容大模型接口并维护多轮对话上下文
 * @param  cfg        客户端配置指针（包含 API URL、密钥、模型名与系统提示词）
 * @param  user_msg   用户本轮输入文本
 * @param  out_reply  输出模型回复或错误提示的缓冲区
 * @param  out_size   out_reply 缓冲区容量（字节）
 * @return 0 表示调用成功；-1 表示参数非法、网络错误或响应解析失败
 */
int http_ask_ai_sync(const app_config_t *cfg, const char *user_msg,
                     char *out_reply, size_t out_size);

/**
 * @brief  清空当前缓存的 AI 多轮对话历史上下文（线程安全）
 */
void http_ai_clear_history(void);

/* =========================================================================
 * 异步工作线程接口
 * ========================================================================= */

/* weather_cb_t: 异步天气查询完成回调函数类型（在 HTTP 工作线程中执行） */
typedef void (*weather_cb_t)(const weather_info_t *info, void *user_data);

/* ai_reply_cb_t: 异步 AI 对话完成回调函数类型（在 HTTP 工作线程中执行） */
typedef void (*ai_reply_cb_t)(bool ok, const char *reply, void *user_data);

/**
 * @brief  启动 HTTP 异步工作线程并初始化任务队列
 * @param  cfg  客户端运行配置指针（内部按值拷贝保存）
 * @return 0 表示启动成功或已在运行；-1 表示参数非法或线程创建失败
 */
int  http_service_start(const app_config_t *cfg);

/**
 * @brief  通知异步工作线程退出并阻塞等待其回收资源
 */
void http_service_stop(void);

/**
 * @brief  投递一个异步实时天气查询任务至工作队列
 * @param  cb         查询完成后的回调函数指针，可为 NULL
 * @param  user_data  透传给回调函数的用户上下文指针
 * @return 0 表示入队成功；-1 表示服务未运行或任务队列已满
 */
int  http_service_request_weather_async(weather_cb_t cb, void *user_data);

/* 复制本次查询的位置，同一回调尚未执行的查询由最新请求替换。 */
int http_service_request_weather_at_async(const weather_location_t *location,
                                          weather_cb_t cb, void *user_data);

/**
 * @brief  投递一个异步 AI 问答任务至工作队列
 * @param  user_msg   用户提问文本（非空）
 * @param  cb         问答完成后的回调函数指针，可为 NULL
 * @param  user_data  透传给回调函数的用户上下文指针
 * @return 0 表示入队成功；-1 表示参数非法、服务未运行或任务队列已满
 */
int  http_service_ask_ai_async(const char *user_msg, ai_reply_cb_t cb, void *user_data);

#endif /* __HTTP_SERVICE_H__ */
