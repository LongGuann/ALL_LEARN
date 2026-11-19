#include "lvgl.h"
#include "port/app_port.h"
#include "ui/app_ui.h"
#include <errno.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#if LVGL_VERSION_MAJOR != 9 || LVGL_VERSION_MINOR != 6 || LVGL_VERSION_PATCH != 0
#error "This workspace is pinned to LVGL 9.6.0; review the port/config before upgrading."
#endif

static volatile sig_atomic_t running = 1;
static void stop_app(int signal_number) { (void)signal_number; running = 0; }

static bool parse_number(const char *text, long min, long max, long *result)
{
    errno = 0;
    char *end;
    long value = strtol(text, &end, 10);
    if(errno || *text == '\0' || *end != '\0' || value < min || value > max) return false;
    *result = value;
    return true;
}

static void usage(const char *name)
{
    printf("Usage: %s [--width N] [--height N] [--duration-ms N] [--self-test] [--screenshot FILE.ppm]\n", name);
    puts("Default size: 1024x600. Duration 0 runs until the window is closed or Ctrl+C.\n"
         "Screenshot export requires the headless build; self-test requires the starter UI.");
}

int main(int argc, char **argv)
{
    long width = 1024, height = 600, duration = 0;
    bool self_test = false;
    const char *screenshot = NULL;
    for(int i = 1; i < argc; ++i) {
        if(strcmp(argv[i], "--help") == 0) { usage(argv[0]); return 0; }
        if(strcmp(argv[i], "--self-test") == 0) { self_test = true; continue; }
        if(strcmp(argv[i], "--screenshot") == 0 && i + 1 < argc) { screenshot = argv[++i]; continue; }
        long *value = NULL;
        long minimum = 1, maximum = 8192;
        if(strcmp(argv[i], "--width") == 0) { value = &width; minimum = 320; }
        else if(strcmp(argv[i], "--height") == 0) { value = &height; minimum = 240; }
        else if(strcmp(argv[i], "--duration-ms") == 0) { value = &duration; minimum = 0; maximum = 86400000; }
        if(value == NULL || i + 1 >= argc || !parse_number(argv[++i], minimum, maximum, value)) {
            usage(argv[0]);
            return 2;
        }
    }
    if(self_test && duration == 0) duration = 120;
    signal(SIGINT, stop_app);
    signal(SIGTERM, stop_app);
    lv_init();
    if(!app_port_init((int)width, (int)height)) { app_port_deinit(); return 1; }
    app_ui_init();
    printf("LVGL %d.%d.%d | %s | %dx%d\n", LVGL_VERSION_MAJOR, LVGL_VERSION_MINOR,
           LVGL_VERSION_PATCH, app_port_name(),
           (int)lv_display_get_horizontal_resolution(lv_display_get_default()),
           (int)lv_display_get_vertical_resolution(lv_display_get_default()));
    if(self_test) {
        if(!app_ui_self_test()) { fputs("FAIL: UI interaction self-test\n", stderr); app_port_deinit(); return 1; }
        puts("PASS: counter, slider, switch and reset");
    }
    fflush(stdout);
    uint32_t start = app_port_millis();
    while(running && (duration == 0 || app_port_millis() - start < (uint32_t)duration)) {
        uint32_t delay = lv_timer_handler();
        if(delay < 1) delay = 1;
        if(delay > 10) delay = 10;
        app_port_sleep(delay);
    }
    int result = 0;
    if(screenshot != NULL && !app_port_write_ppm(screenshot)) result = 1;
    if(strcmp(app_port_name(), "headless renderer") == 0) {
        printf("Rendered frames: %u\n", app_port_frame_count());
        if(app_port_frame_count() == 0) result = 1;
    }
    app_port_deinit();
    return result;
}
