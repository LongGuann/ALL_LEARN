#include "ink_remote.h"
#include <arpa/inet.h>
#include <errno.h>
#include <fcntl.h>
#include <poll.h>
#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/socket.h>
#include <time.h>
#include <unistd.h>

#define FRAME_BYTES (528U * 317U * 4U)
#define HEADER_BYTES 24U
#define RESPONSE_MAX (FRAME_BYTES + HEADER_BYTES + 8192U)

static pthread_mutex_t mutex = PTHREAD_MUTEX_INITIALIZER;
static pthread_cond_t condition = PTHREAD_COND_INITIALIZER;
static pthread_t thread;
static bool started, stopping, wake_requested, pending_ready, status_changed;
static int selected_layout = -1;
static unsigned char front[FRAME_BYTES], pending[FRAME_BYTES];
static ink_remote_status_t view, shared;
static char host[128], port[8], cache_path[256];
static char etag[80];
static lv_img_dsc_t image = {.header = {.cf = LV_IMG_CF_TRUE_COLOR, .w = 528, .h = 317}, .data_size = FRAME_BYTES, .data = front};

static uint32_t u32(const unsigned char * p)
{
    return (uint32_t)p[0] | (uint32_t)p[1] << 8 | (uint32_t)p[2] << 16 | (uint32_t)p[3] << 24;
}

static uint32_t crc32(const unsigned char * data, size_t length)
{
    uint32_t crc = 0xffffffffU;
    while(length--) {
        crc ^= *data++;
        for(unsigned bit = 0; bit < 8; ++bit) crc = (crc >> 1) ^ (0xedb88320U & (0U - (crc & 1U)));
    }
    return ~crc;
}

static bool valid_frame(const unsigned char * data, size_t length)
{
    return length == HEADER_BYTES + FRAME_BYTES && !memcmp(data, "INK2", 4) &&
           data[4] == 16 && data[5] == 2 && data[6] == 61 && data[7] == 1 &&
           u32(data + 12) == FRAME_BYTES && u32(data + 20) < 4 &&
           u32(data + 16) == crc32(data + HEADER_BYTES, FRAME_BYTES);
}

static int connect_server(void)
{
    /* Numeric IPv4 keeps the ARM binary independent of the board's old glibc DNS modules. */
    struct sockaddr_in address = {.sin_family = AF_INET, .sin_port = htons((uint16_t)strtoul(port, NULL, 10))};
    if(inet_pton(AF_INET, host, &address.sin_addr) != 1) return -1;
    int fd = socket(AF_INET, SOCK_STREAM, 0);
    if(fd < 0) return -1;
    int flags = fcntl(fd, F_GETFL, 0);
    fcntl(fd, F_SETFL, flags | O_NONBLOCK);
    int result = connect(fd, (struct sockaddr *)&address, sizeof(address));
    if(result < 0 && errno == EINPROGRESS) {
        struct pollfd wait = {.fd = fd, .events = POLLOUT};
        result = poll(&wait, 1, 1500);
        if(result > 0) {
            int error = 0; socklen_t size = sizeof(error);
            result = getsockopt(fd, SOL_SOCKET, SO_ERROR, &error, &size) == 0 && !error ? 0 : -1;
        }
        else result = -1;
    }
    if(result != 0) { close(fd); return -1; }
    fcntl(fd, F_SETFL, flags);
    struct timeval timeout = {.tv_sec = 2};
    setsockopt(fd, SOL_SOCKET, SO_RCVTIMEO, &timeout, sizeof(timeout));
    setsockopt(fd, SOL_SOCKET, SO_SNDTIMEO, &timeout, sizeof(timeout));
    return fd;
}

static void header_value(const char * headers, const char * name, char * out, size_t cap)
{
    out[0] = 0;
    const char * line = headers;
    while((line = strstr(line, "\r\n"))) {
        line += 2;
        if(!strncasecmp(line, name, strlen(name)) && line[strlen(name)] == ':') {
            line += strlen(name) + 1;
            while(*line == ' ') ++line;
            const char * end = strstr(line, "\r\n");
            size_t n = end ? (size_t)(end - line) : strlen(line);
            if(n >= cap) n = cap - 1;
            memcpy(out, line, n); out[n] = 0; return;
        }
    }
}

static int request(const char * path, const char * body, unsigned char * response, size_t * length, size_t * body_offset)
{
    int fd = connect_server();
    if(fd < 0) return -1;
    char headers[1600];
    int size = snprintf(headers, sizeof(headers), "%s %s HTTP/1.0\r\nHost: %s:%s\r\nConnection: close\r\n%s%s%sContent-Type: application/json\r\nContent-Length: %zu\r\n\r\n%s",
                        body ? "POST" : "GET", path, host, port,
                        !body && etag[0] ? "If-None-Match: " : "", !body ? etag : "", !body && etag[0] ? "\r\n" : "",
                        body ? strlen(body) : 0, body ? body : "");
    if(size < 0 || (size_t)size >= sizeof(headers)) { close(fd); return -1; }
    size_t sent = 0;
    while(sent < (size_t)size) {
        ssize_t n = send(fd, headers + sent, size - sent, MSG_NOSIGNAL);
        if(n <= 0) { close(fd); return -1; }
        sent += (size_t)n;
    }
    *length = 0;
    for(;;) {
        if(*length >= RESPONSE_MAX) { close(fd); return -1; }
        ssize_t n = recv(fd, response + *length, RESPONSE_MAX - *length, 0);
        if(n < 0 && errno == EINTR) continue;
        if(n < 0) { close(fd); return -1; }
        if(n == 0) break;
        *length += (size_t)n;
    }
    close(fd);
    response[*length] = 0;
    char * end = strstr((char *)response, "\r\n\r\n");
    if(!end || (size_t)(end - (char *)response) > 8192) return -1;
    *body_offset = (size_t)(end - (char *)response) + 4;
    *end = 0;
    int status = 0;
    if(sscanf((char *)response, "HTTP/%*s %d", &status) != 1) return -1;
    char value[40];
    header_value((char *)response, "Content-Length", value, sizeof(value));
    if(!value[0] || strtoul(value, NULL, 10) != *length - *body_offset) return -1;
    return status;
}

static void save_cache(const unsigned char * frame, size_t length)
{
    char temporary[300];
    snprintf(temporary, sizeof(temporary), "%s.tmp-%ld", cache_path, (long)getpid());
    FILE * file = fopen(temporary, "wb");
    if(!file) return;
    bool ok = fwrite(frame, 1, length, file) == length;
    if(fflush(file) || fsync(fileno(file))) ok = false;
    if(fclose(file)) ok = false;
    if(ok) rename(temporary, cache_path);
    else unlink(temporary);
}

static void * worker(void * unused)
{
    (void)unused;
    unsigned char * buffer = malloc(RESPONSE_MAX + 1);
    if(!buffer) return NULL;
    while(true) {
        pthread_mutex_lock(&mutex);
        bool quit = stopping;
        int layout = selected_layout;
        selected_layout = -1;
        uint32_t version = shared.version;
        wake_requested = false;
        pthread_mutex_unlock(&mutex);
        if(quit) break;
        size_t length = 0, offset = 0;
        int command_result = 0;
        if(layout >= 0 && version) {
            static const char * names[] = {"dashboard", "tasks", "week", "note"};
            struct timespec now; clock_gettime(CLOCK_REALTIME, &now);
            char body[320];
            snprintf(body, sizeof(body), "{\"command_id\":\"rk-%ld-%ld-%ld\",\"expected_version\":%u,\"config\":{\"template\":\"%s\",\"rotation_minutes\":0}}",
                     (long)getpid(), (long)now.tv_sec, now.tv_nsec, version, names[layout]);
            command_result = request("/api/display", body, buffer, &length, &offset);
        }
        int result = request("/api/device/preview.bin", NULL, buffer, &length, &offset);
        bool valid = result == 200 && valid_frame(buffer + offset, length - offset);
        char new_etag[80] = "", version_header[40] = "", layout_header[40] = "";
        if(valid || result == 304) {
            header_value((char *)buffer, "ETag", new_etag, sizeof(new_etag));
            header_value((char *)buffer, "X-State-Version", version_header, sizeof(version_header));
            header_value((char *)buffer, "X-Template", layout_header, sizeof(layout_header));
        }
        pthread_mutex_lock(&mutex);
        bool online = valid || (result == 304 && shared.has_frame);
        if(shared.online != online) status_changed = true;
        shared.online = online;
        char prior_error[128]; snprintf(prior_error, sizeof(prior_error), "%s", shared.error);
        snprintf(shared.error, sizeof(shared.error), "%s", command_result == 409 ? "后台版本已变化，请重试切换" : online ? "HTTP 后台已连接" : "后台未连接，保留最后有效画面");
        if(strcmp(prior_error, shared.error)) status_changed = true;
        if(online) {
            if(version_header[0]) {
                uint32_t next = (uint32_t)strtoul(version_header, NULL, 10);
                if(next != shared.version) status_changed = true;
                shared.version = next;
            }
            if(layout_header[0]) shared.layout = (uint32_t)strtoul(layout_header, NULL, 10);
            if(new_etag[0]) snprintf(etag, sizeof(etag), "%s", new_etag);
        }
        if(valid) {
            memcpy(pending, buffer + offset + HEADER_BYTES, FRAME_BYTES);
            shared.version = u32(buffer + offset + 8);
            shared.layout = u32(buffer + offset + 20);
            shared.has_frame = true;
            pending_ready = true;
            status_changed = true;
        }
        pthread_mutex_unlock(&mutex);
        if(valid) save_cache(buffer + offset, length - offset);
        pthread_mutex_lock(&mutex);
        if(!stopping && !wake_requested) {
            struct timespec deadline; clock_gettime(CLOCK_REALTIME, &deadline); deadline.tv_sec += 5;
            pthread_cond_timedwait(&condition, &mutex, &deadline);
        }
        pthread_mutex_unlock(&mutex);
    }
    free(buffer);
    return NULL;
}

void ink_remote_init(void)
{
    const char * url = getenv("INK_BACKEND_URL");
    if(!url || !*url) return;
    memset(&shared, 0, sizeof(shared));
    memset(&view, 0, sizeof(view));
    shared.enabled = true;
    snprintf(shared.endpoint, sizeof(shared.endpoint), "%s", url);
    if(strncmp(url, "http://", 7) || strlen(url) >= 150 || strpbrk(url, "\r\n\t ")) {
        snprintf(shared.error, sizeof(shared.error), "后台地址应为 http://局域网IP:端口");
        view = shared; return;
    }
    char authority[160]; snprintf(authority, sizeof(authority), "%s", url + 7);
    char * slash = strchr(authority, '/');
    if(slash && slash[1]) { snprintf(shared.error, sizeof(shared.error), "后台地址不能包含路径"); view = shared; return; }
    if(slash) *slash = 0;
    char * colon = strchr(authority, ':');
    if(colon) *colon++ = 0;
    if(!authority[0] || strlen(authority) >= sizeof(host)) { view = shared; return; }
    snprintf(host, sizeof(host), "%s", authority);
    if(!strcmp(host, "localhost")) snprintf(host, sizeof(host), "127.0.0.1");
    struct in_addr address;
    if(inet_pton(AF_INET, host, &address) != 1) { snprintf(shared.error, sizeof(shared.error), "请填写后台电脑的 IPv4 地址"); view = shared; return; }
    snprintf(port, sizeof(port), "%s", colon ? colon : "8765");
    char * end = NULL; long port_number = strtol(port, &end, 10);
    if(!end || *end || port_number < 1 || port_number > 65535) { snprintf(shared.error, sizeof(shared.error), "后台端口不正确"); view = shared; return; }
    const char * cache = getenv("INK_CACHE_PATH");
    if(cache) snprintf(cache_path, sizeof(cache_path), "%s", cache);
    else snprintf(cache_path, sizeof(cache_path), "/tmp/moxu-preview-%08x.bin", crc32((const unsigned char *)url, strlen(url)));
    unsigned char * data = malloc(HEADER_BYTES + FRAME_BYTES + 1);
    FILE * file = fopen(cache_path, "rb");
    if(file && data) {
        size_t size = fread(data, 1, HEADER_BYTES + FRAME_BYTES + 1, file);
        if(valid_frame(data, size)) {
            memcpy(front, data + HEADER_BYTES, FRAME_BYTES);
            shared.has_frame = true; shared.version = u32(data + 8); shared.layout = u32(data + 20);
        }
    }
    if(file) fclose(file);
    free(data);
    snprintf(shared.error, sizeof(shared.error), "%s", shared.has_frame ? "正在连接后台，当前显示有效缓存" : "正在连接局域网后台");
    view = shared;
    stopping = false;
    if(!pthread_create(&thread, NULL, worker, NULL)) { started = true; atexit(ink_remote_stop); }
    else { snprintf(view.error, sizeof(view.error), "网络线程启动失败"); }
}

bool ink_remote_poll(void)
{
    if(!started) return false;
    pthread_mutex_lock(&mutex);
    bool changed = status_changed || pending_ready;
    if(pending_ready) {
        memcpy(front, pending, FRAME_BYTES);
        pending_ready = false;
        lv_img_cache_invalidate_src(&image);
    }
    view = shared;
    status_changed = false;
    pthread_mutex_unlock(&mutex);
    return changed;
}

const ink_remote_status_t * ink_remote_status(void) { return &view; }
const lv_img_dsc_t * ink_remote_image(void) { return &image; }

void ink_remote_select(unsigned layout)
{
    if(layout >= 4 || !started) return;
    pthread_mutex_lock(&mutex);
    selected_layout = (int)layout;
    wake_requested = true; pthread_cond_signal(&condition);
    pthread_mutex_unlock(&mutex);
}

void ink_remote_refresh(void)
{
    if(!started) return;
    pthread_mutex_lock(&mutex);
    wake_requested = true; pthread_cond_signal(&condition);
    pthread_mutex_unlock(&mutex);
}

void ink_remote_stop(void)
{
    if(!started) return;
    pthread_mutex_lock(&mutex);
    stopping = true; pthread_cond_signal(&condition);
    pthread_mutex_unlock(&mutex);
    pthread_join(thread, NULL);
    started = false;
}
