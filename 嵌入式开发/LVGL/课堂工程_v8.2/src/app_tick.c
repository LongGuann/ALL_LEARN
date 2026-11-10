#include "app_tick.h"
#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <time.h>

uint32_t app_tick_get_ms(void)
{
    static uint64_t epoch_ms;
    static int started;
    struct timespec now;
    if (clock_gettime(CLOCK_MONOTONIC, &now) != 0) {
        perror("clock_gettime");
        exit(EXIT_FAILURE);
    }
    uint64_t milliseconds = (uint64_t)now.tv_sec * 1000U
                          + (uint64_t)now.tv_nsec / 1000000U;
    if (!started) {
        epoch_ms = milliseconds;
        started = 1;
    }
    return (uint32_t)(milliseconds - epoch_ms);
}

void app_sleep_ms(unsigned milliseconds)
{
    struct timespec delay = {
        .tv_sec = milliseconds / 1000U,
        .tv_nsec = (long)(milliseconds % 1000U) * 1000000L
    };
    while (nanosleep(&delay, &delay) != 0 && errno == EINTR) {
    }
}
