#include "port/app_port.h"
#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <time.h>

#if defined(APP_BACKEND_X11)
#include <X11/Xlib.h>
#endif

static lv_display_t *display;
static unsigned frame_count;
#if defined(APP_BACKEND_HEADLESS)
static uint8_t *framebuffer;
static int frame_width;
static int frame_height;

static void headless_flush(lv_display_t *disp, const lv_area_t *area, uint8_t *pixels)
{
    (void)area;
    (void)pixels;
    frame_count++;
    lv_display_flush_ready(disp);
}
#endif

uint32_t app_port_millis(void)
{
    struct timespec now;
    clock_gettime(CLOCK_MONOTONIC, &now);
    return (uint32_t)((uint64_t)now.tv_sec * 1000U + (uint64_t)now.tv_nsec / 1000000U);
}

void app_port_sleep(uint32_t ms)
{
    struct timespec remaining = {.tv_sec = ms / 1000U, .tv_nsec = (long)(ms % 1000U) * 1000000L};
    while(nanosleep(&remaining, &remaining) != 0 && errno == EINTR) {}
}

const char *app_port_name(void)
{
#if defined(APP_BACKEND_X11)
    return "X11 desktop";
#elif defined(APP_BACKEND_FBDEV)
    return "Linux framebuffer";
#else
    return "headless renderer";
#endif
}

bool app_port_init(int width, int height)
{
    lv_tick_set_cb(app_port_millis);
#if defined(APP_BACKEND_X11)
    /* Check before calling the upstream driver, which expects a working server. */
    Display *probe = XOpenDisplay(NULL);
    if(probe == NULL) {
        fprintf(stderr, "Cannot open DISPLAY. Run in a desktop terminal, or build the headless target.\n");
        return false;
    }
    XCloseDisplay(probe);
    display = lv_x11_window_create("LVGL 9.6 | Work + Learn", width, height);
    if(display == NULL) return false;
    lv_x11_inputs_create(display, NULL);
    /* Give the invisible upstream pointer a small, reusable LVGL cursor. */
    lv_obj_t *cursor = lv_label_create(lv_display_get_layer_sys(display));
    lv_label_set_text(cursor, LV_SYMBOL_PLUS);
    lv_obj_set_style_text_color(cursor, lv_color_hex(0x2563EB), 0);
    lv_indev_t *indev = NULL;
    while((indev = lv_indev_get_next(indev)) != NULL) {
        if(lv_indev_get_type(indev) == LV_INDEV_TYPE_POINTER) {
            lv_indev_set_cursor(indev, cursor);
            break;
        }
    }
#elif defined(APP_BACKEND_FBDEV)
    (void)width;
    (void)height;
    const char *fb_path = getenv("LVGL_FBDEV");
    if(fb_path == NULL || *fb_path == '\0') fb_path = "/dev/fb0";
    display = lv_linux_fbdev_create();
    if(display == NULL) return false;
    if(lv_linux_fbdev_set_file(display, fb_path) != LV_RESULT_OK) {
        fprintf(stderr, "Cannot initialize framebuffer %s. Check device path and permissions.\n", fb_path);
        return false;
    }
    /* Default to the RK3568 Goodix node confirmed for this board.
     * LVGL_EVDEV overrides it; an explicitly empty value disables touch. */
    const char *input_path = getenv("LVGL_EVDEV");
    if(input_path == NULL) input_path = "/dev/input/event6";
    if(*input_path != '\0') {
        lv_indev_t *input = lv_evdev_create(LV_INDEV_TYPE_POINTER, input_path);
        if(input == NULL) {
            fprintf(stderr, "Cannot open touch input %s. Set LVGL_EVDEV to the correct device path, "
                    "or set LVGL_EVDEV= to disable touch.\n", input_path);
            return false;
        }
        lv_indev_set_display(input, display);
        printf("Touch input: %s\n", input_path);
    }
    else {
        fprintf(stderr, "Touch input disabled (LVGL_EVDEV is empty).\n");
    }
#else
    frame_width = width;
    frame_height = height;
    size_t size = (size_t)width * (size_t)height * 4U;
    framebuffer = calloc(1, size);
    if(framebuffer == NULL) return false;
    display = lv_display_create(width, height);
    if(display == NULL) return false;
    lv_display_set_color_format(display, LV_COLOR_FORMAT_XRGB8888);
    lv_display_set_buffers(display, framebuffer, NULL, (uint32_t)size, LV_DISPLAY_RENDER_MODE_FULL);
    lv_display_set_flush_cb(display, headless_flush);
#endif
    return true;
}

unsigned app_port_frame_count(void)
{
    return frame_count;
}

bool app_port_write_ppm(const char *path)
{
#if defined(APP_BACKEND_HEADLESS)
    if(framebuffer == NULL || frame_count == 0) return false;
    FILE *file = fopen(path, "wb");
    if(file == NULL) return false;
    bool ok = fprintf(file, "P6\n%d %d\n255\n", frame_width, frame_height) > 0;
    for(size_t i = 0; ok && i < (size_t)frame_width * (size_t)frame_height; ++i) {
        uint8_t rgb[3] = {framebuffer[i * 4U + 2U], framebuffer[i * 4U + 1U], framebuffer[i * 4U]};
        ok = fwrite(rgb, sizeof(rgb), 1, file) == 1;
    }
    return fclose(file) == 0 && ok;
#else
    (void)path;
    fprintf(stderr, "--screenshot is available in the headless build only.\n");
    return false;
#endif
}

void app_port_deinit(void)
{
#if !defined(APP_BACKEND_X11)
    lv_deinit();
#if defined(APP_BACKEND_HEADLESS)
    free(framebuffer);
    framebuffer = NULL;
#endif
#endif
    /* The X11 driver owns its tick thread and stops it on window-close.
     * On signal/duration exit, process exit releases that driver as a unit. */
}
