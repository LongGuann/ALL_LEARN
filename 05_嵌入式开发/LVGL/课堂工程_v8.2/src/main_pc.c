#include "lvgl/lvgl.h"
#include "lv_drivers/sdl/sdl.h"
#include "app_tick.h"
#include "ui.h"
#include <SDL.h>
#include <stdio.h>

int main(void)
{
    /* Check the display session before entering the legacy driver's void init. */
    if (SDL_Init(SDL_INIT_VIDEO) != 0) {
        fprintf(stderr, "SDL video initialization failed: %s\n", SDL_GetError());
        return 1;
    }

    lv_init();
    sdl_init();

    static lv_color_t pixels[SDL_HOR_RES * 40];
    static lv_disp_draw_buf_t draw_buffer;
    lv_disp_draw_buf_init(&draw_buffer, pixels, NULL, SDL_HOR_RES * 40);

    static lv_disp_drv_t display;
    lv_disp_drv_init(&display);
    display.hor_res = SDL_HOR_RES;
    display.ver_res = SDL_VER_RES;
    display.draw_buf = &draw_buffer;
    display.flush_cb = sdl_display_flush;
    if (lv_disp_drv_register(&display) == NULL) {
        fprintf(stderr, "Display registration failed.\n");
        return 1;
    }

    static lv_indev_drv_t mouse;
    lv_indev_drv_init(&mouse);
    mouse.type = LV_INDEV_TYPE_POINTER;
    mouse.read_cb = sdl_mouse_read;
    if (lv_indev_drv_register(&mouse) == NULL) {
        fprintf(stderr, "Mouse registration failed.\n");
        return 1;
    }

    app_ui_create("Ubuntu SDL2");
    printf("LVGL %d.%d.%d, SDL2, %dx%d, %d-bit\n",
           LVGL_VERSION_MAJOR, LVGL_VERSION_MINOR, LVGL_VERSION_PATCH,
           SDL_HOR_RES, SDL_VER_RES, LV_COLOR_DEPTH);
    fflush(stdout);

    for (;;) {
        lv_timer_handler();
        app_sleep_ms(5);
    }
}
