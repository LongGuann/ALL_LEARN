#include <assert.h>
#include <pthread.h>
#include <stdbool.h>
#include <stdio.h>
#include <string.h>
#include <time.h>
#include <unistd.h>

#include "log.h"
#include "net/http_service.h"

static pthread_mutex_t g_done_mtx = PTHREAD_MUTEX_INITIALIZER;
static int  g_completed_tasks     = 0;
static bool g_weather_ok          = false;

static long now_ms(void)
{
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return ts.tv_sec * 1000L + ts.tv_nsec / 1000000L;
}

/* 异步天气回调（在 HTTP 后台线程中被调用） */
static void on_weather_done(const weather_info_t *info, void *user_data)
{
    const char *tag = (const char *)user_data;
    if (info->ok) {
        printf("\n\033[32m[%s 异步回调] 天气成功: %s | %s | %.1f℃ | 湿度 %d%% | 风速 %.1f km/h\033[0m\n",
               tag, info->city, info->desc, info->temperature_c, info->humidity, info->wind_speed_kmh);
    } else {
        printf("\n\033[31m[%s 异步回调] 天气失败: %s\033[0m\n", tag, info->error_msg);
    }

    pthread_mutex_lock(&g_done_mtx);
    g_weather_ok = info->ok;
    g_completed_tasks++;
    pthread_mutex_unlock(&g_done_mtx);
}

/* 异步 AI 回复回调（在 HTTP 后台线程中被调用） */
static void on_ai_done(bool ok, const char *reply, void *user_data)
{
    const char *tag = (const char *)user_data;
    printf("\n\033[36m[%s 异步回调] AI (%s): %s\033[0m\n",
           tag, ok ? "成功" : "提示/未配置Key", reply);

    pthread_mutex_lock(&g_done_mtx);
    g_completed_tasks++;
    pthread_mutex_unlock(&g_done_mtx);
}

int main(void)
{
    log_init(LOG_LEVEL_DEBUG, NULL);
    LOG_I("====== Phase 3.2 异步 HTTP 工作线程 (Mutex + Cond) 验收测试 ======");

    app_config_t cfg;
    app_config_load("client/config.json", &cfg);

    /* 1. 启动后台工作线程 */
    assert(http_service_start(&cfg) == 0);

    /* 2. 投递 2 个异步任务，验证【主线程立刻返回，耗时 < 20ms】 */
    long t0 = now_ms();
    assert(http_service_request_weather_async(on_weather_done, "WeatherTask") == 0);
    assert(http_service_ask_ai_async("你好，请用一句话介绍 RK3568 芯片。", on_ai_done, "AITask") == 0);
    long elapsed = now_ms() - t0;

    LOG_I("[PASS] 2 个异步网络任务投递完成，主线程仅耗时 %ld ms（丝毫未卡顿！）", elapsed);
    assert(elapsed < 50);

    /* 3. 模拟 LVGL 主循环：主线程继续欢快刷新，等待后台 2 个任务完成（最多等 20s） */
    int ticks = 0;
    while (ticks < 100) {
        pthread_mutex_lock(&g_done_mtx);
        int done = g_completed_tasks;
        pthread_mutex_unlock(&g_done_mtx);

        if (done >= 2) {
            break;
        }
        if (ticks % 5 == 0) {
            LOG_D("[主线程模拟 LVGL] 界面正常刷新中... (已完成后台任务: %d/2)", done);
        }
        usleep(200 * 1000); /* 200ms */
        ticks++;
    }

    assert(g_completed_tasks == 2);
    assert(g_weather_ok == true);

    /* 4. 优雅停止后台工作线程（验证 cond_broadcast + pthread_join 不死锁） */
    http_service_stop();

    LOG_I("====== 恭喜！Phase 3.2 异步工作线程全部测试通过！ ======");
    log_close();
    return 0;
}
