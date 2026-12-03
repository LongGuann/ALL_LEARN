/*
 * 先从 main() 开始读。程序用 libcurl 请求天气，再用 cJSON 读取响应。
 * ./weather_api 北京 可以指定城市，直接运行 ./weather_api 默认查北京。
 * AppCode 从终端的 WEATHER_APPCODE 环境变量读取。
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include <curl/curl.h>

#include "cJSON.h"

static const char weather_url[] =
    "https://getweather.market.alicloudapi.com/lundear/weather1d";

struct WeatherResponse {
    char body[64 * 1024 + 1];
    size_t length;
};

/* 每收到一小段响应，libcurl 就调用一次这个函数。 */
static size_t save_response(char *chunk, size_t size, size_t count, void *userdata)
{
    /* userdata 就是发请求时通过 CURLOPT_WRITEDATA 传进来的 response。 */
    struct WeatherResponse *response = userdata;
    size_t bytes = size * count;

    /* 数组末尾要给 '\0' 留一个位置。空间不足就让 libcurl 停止接收。 */
    if (bytes > sizeof response->body - response->length - 1) {
        return 0;
    }

    /* 从已接收数据的末尾继续写，避免覆盖上一段。 */
    memcpy(response->body + response->length, chunk, bytes);
    response->length += bytes;
    response->body[response->length] = '\0';
    return bytes;
}

static int request_weather(const char *city, const char *appcode,
                           struct WeatherResponse *response)
{
    /* 把 AppCode 放进 Authorization 请求头，让阿里云验证调用身份。 */
    char auth_header[256];
    int header_length = snprintf(auth_header, sizeof auth_header,
                                 "Authorization: APPCODE %s", appcode);
    if (header_length < 0 || (size_t)header_length >= sizeof auth_header ||
        strpbrk(appcode, "\r\n") != NULL) {
        fputs("WEATHER_APPCODE 格式错误。\n", stderr);
        return 1;
    }

    CURL *curl = curl_easy_init();
    if (curl == NULL) {
        fputs("无法初始化 HTTPS 请求。\n", stderr);
        return 1;
    }

    /* 把中文城市名做 URL 编码，再拼成 /weather1d?areaCn=编码后的城市。 */
    char *encoded_city = curl_easy_escape(curl, city, 0);
    if (encoded_city == NULL) {
        fputs("城市名编码失败。\n", stderr);
        curl_easy_cleanup(curl);
        return 1;
    }
    char url[1024];
    int url_length = snprintf(url, sizeof url, "%s?areaCn=%s", weather_url,
                              encoded_city);
    /* snprintf 已经把编码后的城市名复制进 url。 */
    curl_free(encoded_city);
    if (url_length < 0 || (size_t)url_length >= sizeof url) {
        fputs("城市名过长。\n", stderr);
        curl_easy_cleanup(curl);
        return 1;
    }

    /* libcurl 用链表保存请求头。这里的链表只含 Authorization 一项。 */
    struct curl_slist *headers = curl_slist_append(NULL, auth_header);
    if (headers == NULL) {
        fputs("无法创建请求头。\n", stderr);
        curl_easy_cleanup(curl);
        return 1;
    }

    /* 配置 GET 请求。最后两项指定收到响应时调用谁、把数据存在哪里。 */
    if (curl_easy_setopt(curl, CURLOPT_URL, url) != CURLE_OK ||
        curl_easy_setopt(curl, CURLOPT_HTTPGET, 1L) != CURLE_OK ||
        curl_easy_setopt(curl, CURLOPT_HTTPHEADER, headers) != CURLE_OK ||
        curl_easy_setopt(curl, CURLOPT_CONNECTTIMEOUT, 5L) != CURLE_OK ||
        curl_easy_setopt(curl, CURLOPT_TIMEOUT, 15L) != CURLE_OK ||
        curl_easy_setopt(curl, CURLOPT_WRITEFUNCTION, save_response) != CURLE_OK ||
        curl_easy_setopt(curl, CURLOPT_WRITEDATA, response) != CURLE_OK) {
        fputs("无法设置 HTTPS 请求选项。\n", stderr);
        curl_easy_cleanup(curl);
        curl_slist_free_all(headers);
        return 1;
    }

    /* 到这里才真正发出请求。返回时，响应体已经交给 save_response。 */
    CURLcode result = curl_easy_perform(curl);
    long http_status = 0;
    if (result == CURLE_OK) {
        result = curl_easy_getinfo(curl, CURLINFO_RESPONSE_CODE, &http_status);
    }

    /* 请求和请求头可以释放了。JSON 文本仍然保存在 response->body。 */
    curl_easy_cleanup(curl);
    curl_slist_free_all(headers);

    if (result == CURLE_WRITE_ERROR) {
        fputs("响应超过示例缓冲区的 64 KiB 上限。\n", stderr);
        return 1;
    }
    if (result != CURLE_OK) {
        fprintf(stderr, "HTTPS 请求失败：%s\n", curl_easy_strerror(result));
        return 1;
    }
    if (http_status != 200) {
        fprintf(stderr, "HTTP 请求失败，状态码 %ld。\n", http_status);
        return 1;
    }
    printf("HTTP %ld\n", http_status);
    return 0;
}

static int print_weather(const char *json_text)
{
    /* 和练习中的 cJSON_Parse 一样，把字符串解析为树。最后的 1 要求读完整段。 */
    cJSON *root = cJSON_ParseWithOpts(json_text, NULL, 1);
    if (!cJSON_IsObject(root)) {
        fputs("响应体不是完整的 JSON 对象。\n", stderr);
        cJSON_Delete(root);
        return 1;
    }

    /* HTTP 200 表示已收到正常的 HTTP 响应，查询结果要看 JSON 里的 code。 */
    const cJSON *code = cJSON_GetObjectItemCaseSensitive(root, "code");
    int weather_found = 0;
    if (cJSON_IsString(code)) {
        /* 实测成功时是字符串 "0"。strcmp 返回 0 表示两个字符串相同。 */
        weather_found = strcmp(code->valuestring, "0") == 0;
    } else if (cJSON_IsNumber(code)) {
        weather_found = code->valuedouble == 0;
    }
    if (!weather_found) {
        const cJSON *desc = cJSON_GetObjectItemCaseSensitive(root, "desc");
        if (cJSON_IsString(desc)) {
            fprintf(stderr, "天气查询失败：%s\n", desc->valuestring);
        } else {
            fputs("天气查询失败，请查看接口响应。\n", stderr);
        }
        cJSON_Delete(root);
        return 1;
    }

    /* 和练习里取 address.country 一样。这里先找 data，再找 cityInfo 和 now。 */
    const cJSON *data = cJSON_GetObjectItemCaseSensitive(root, "data");
    const cJSON *city_info = cJSON_GetObjectItemCaseSensitive(data, "cityInfo");
    const cJSON *now = cJSON_GetObjectItemCaseSensitive(data, "now");
    const cJSON *city = cJSON_GetObjectItemCaseSensitive(city_info, "cityCn");
    const cJSON *weather = cJSON_GetObjectItemCaseSensitive(now, "weather");
    const cJSON *temp = cJSON_GetObjectItemCaseSensitive(now, "temp");

    /* 字段缺失时会得到 NULL。先检查类型，确认后再读 valuestring。 */
    if (!cJSON_IsString(city) || !cJSON_IsString(weather)) {
        fputs("响应缺少有效的城市或天气字段。\n", stderr);
        cJSON_Delete(root);
        return 1;
    }

    /* JSON 里的 "2.4" 是字符串，2.4 是数字，读取方式不同。 */
    if (cJSON_IsString(temp)) {
        printf("%s：%s，%s °C\n", city->valuestring, weather->valuestring,
               temp->valuestring);
    } else if (cJSON_IsNumber(temp)) {
        printf("%s：%s，%g °C\n", city->valuestring, weather->valuestring,
               temp->valuedouble);
    } else {
        fputs("响应缺少有效的温度字段。\n", stderr);
        cJSON_Delete(root);
        return 1;
    }

    /* 释放根节点时，city、weather、temp 等子节点也会一起释放。 */
    cJSON_Delete(root);
    return 0;
}

int main(int argc, char *argv[])
{
    /* 第一步，读取城市和 AppCode。 */
    const char *city = "北京";
    if (argc == 2) {
        city = argv[1];
    }
    if (argc > 2 || city[0] == '\0') {
        fprintf(stderr, "用法：%s [城市名]\n", argv[0]);
        return 1;
    }
    const char *appcode = getenv("WEATHER_APPCODE");
    if (appcode == NULL || appcode[0] == '\0') {
        fputs("请设置 WEATHER_APPCODE 环境变量。\n", stderr);
        return 1;
    }

    /* 第二步，启动 libcurl，把收到的 JSON 保存到 response。 */
    CURLcode result = curl_global_init(CURL_GLOBAL_DEFAULT);
    if (result != CURLE_OK) {
        fprintf(stderr, "libcurl 初始化失败：%s\n", curl_easy_strerror(result));
        return 1;
    }
    struct WeatherResponse response = {0};
    int status = request_weather(city, appcode, &response);
    curl_global_cleanup();
    if (status != 0) {
        return 1;
    }

    /* 第三步，把收到的 JSON 文本交给 cJSON。 */
    return print_weather(response.body);
}
