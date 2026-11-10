#include "lvgl/lvgl.h"
#include "lv_drivers/display/fbdev.h"
#include "lv_drivers/indev/evdev.h"
#include "app_tick.h"
#include "ui.h"
#include <fcntl.h>
#include <linux/fb.h>
#include <stdio.h>
#include <stdlib.h>
#include <sys/ioctl.h>
#include <unistd.h>

int main(void)
{
    struct fb_var_screeninfo info;
    int descriptor = open(FBDEV_PATH, O_RDWR);
    if (descriptor < 0) {
        perror(FBDEV_PATH);
        return 1;
    }
    if (ioctl(descriptor, FBIOGET_VSCREENINFO, &info) != 0) {
        perror("FBIOGET_VSCREENINFO");
        close(descriptor);
        return 1;
    }
    close(descriptor);

    /* This v8.2 fbdev driver copies pixels without generic format conversion. */
    if (info.bits_per_pixel != LV_COLOR_DEPTH ||
        (info.bits_per_pixel != 16 && info.bits_per_pixel != 32)) {
        fprintf(stderr, "Framebuffer is %u-bit, application is %d-bit. "
                "Rebuild with matching APP_COLOR_DEPTH (16 or 32).\n",
                info.bits_per_pixel, LV_COLOR_DEPTH);
        return 1;
    }
    int rgb_matches = info.red.msb_right == 0 && info.green.msb_right == 0 &&
        info.blue.msb_right == 0 &&
        ((info.bits_per_pixel == 32 && info.red.offset == 16 &&
          info.green.offset == 8 && info.blue.offset == 0 &&
          info.red.length == 8 && info.green.length == 8 && info.blue.length == 8) ||
         (info.bits_per_pixel == 16 && info.red.offset == 11 &&
          info.green.offset == 5 && info.blue.offset == 0 &&
          info.red.length == 5 && info.green.length == 6 && info.blue.length == 5));
    if (!rgb_matches) {
        fprintf(stderr, "Framebuffer channel layout requires driver adaptation.\n");
        return 1;
    }

    lv_init();
    fbdev_init();
    uint32_t width = 0, height = 0;
    fbdev_get_sizes(&width, &height);
    if (width == 0 || height == 0 || width > 32767 || height > 32767) {
        fprintf(stderr, "Framebuffer initialization/resolution is not usable.\n");
        return 1;
    }

    lv_color_t *pixels = malloc((size_t)width * 40 * sizeof(*pixels));
    if (pixels == NULL) {
        perror("draw buffer allocation");
        return 1;
    }
    static lv_disp_draw_buf_t draw_buffer;
    lv_disp_draw_buf_init(&draw_buffer, pixels, NULL, width * 40);
    static lv_disp_drv_t display;
    lv_disp_drv_init(&display);
    display.hor_res = (lv_coord_t)width;
    display.ver_res = (lv_coord_t)height;
    display.draw_buf = &draw_buffer;
    display.flush_cb = fbdev_flush;
    if (lv_disp_drv_register(&display) == NULL) {
        fprintf(stderr, "Display registration failed.\n");
        return 1;
    }

#if USE_EVDEV
    if (!evdev_set_file(EVDEV_NAME)) {
        return 1;
    }
    static lv_indev_drv_t touch;
    lv_indev_drv_init(&touch);
    touch.type = LV_INDEV_TYPE_POINTER;
    touch.read_cb = evdev_read;
    if (lv_indev_drv_register(&touch) == NULL) {
        fprintf(stderr, "Touch registration failed.\n");
        return 1;
    }
#endif

    app_ui_create("Linux framebuffer");
    printf("LVGL 8.2: %s, %ux%u, %u-bit; input: %s\n",
           FBDEV_PATH, width, height, info.bits_per_pixel,
           APP_INPUT_DEVICE[0] ? APP_INPUT_DEVICE : "disabled");
    fflush(stdout);
    for (;;) {
        lv_timer_handler();
        app_sleep_ms(5);
    }
}
