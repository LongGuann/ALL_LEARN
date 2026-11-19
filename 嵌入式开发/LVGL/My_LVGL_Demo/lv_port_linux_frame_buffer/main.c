#include "lvgl/lvgl.h"
#include "lv_drivers/display/fbdev.h"
#include "lv_drivers/indev/evdev.h"
#include "app_tick.h"
#include "ui/app_ui.h"
#include "ui/ui.h"
#include "app/ink_app.h"
#include <stdlib.h>
#include <unistd.h>
#include <stdio.h>
#include <signal.h>
#include <time.h>

#define DISP_HOR_RES 1024
#define DISP_VER_RES 600
#define DISP_BUF_SIZE (DISP_HOR_RES * DISP_VER_RES)

/*The board has a touchscreen, so no pointer image is drawn by default.
 *Set it to 1 when running with a mouse.*/
#define SHOW_MOUSE_CURSOR 0

static volatile sig_atomic_t running = 1;

static void stop_demo(int sig)
{
    (void)sig;
    running = 0;
}

int main(void)
{
    setenv("TZ", "Asia/Shanghai", 1);
    tzset();
    // 注册脱出信号
    signal(SIGINT, stop_demo);
    signal(SIGTERM, stop_demo);

    /*LittlevGL init
      初始化LVGL内核, 内存, 定时器
    */
    lv_init();

    /*Linux frame buffer device init
        打开/dev/fb0文件, 读取分辨率,bpp,行跨度等数据
    */
    fbdev_init();

    // 屏幕分辨率校验, 如果分辨率不一致直接退出报错, 分辨率一致则正常进行程序
    uint32_t width = 0, height = 0;
    fbdev_get_sizes(&width, &height);
    if(width != DISP_HOR_RES || height != DISP_VER_RES) {
        fprintf(stderr, "Expected %dx%d framebuffer, got %ux%u\n",
                DISP_HOR_RES, DISP_VER_RES, width, height);
        fbdev_exit();
        return 1;
    }

    /*A small buffer for LittlevGL to draw the screen's content*/
    // 绘制屏幕缓冲
    static lv_color_t buf[DISP_BUF_SIZE];

    /*Initialize a descriptor for the buffer*/
    static lv_disp_draw_buf_t disp_buf;
    lv_disp_draw_buf_init(&disp_buf, buf, NULL, DISP_BUF_SIZE);

    /*Initialize and register a display driver*/
    // 注册显示驱动
    static lv_disp_drv_t disp_drv;
    lv_disp_drv_init(&disp_drv);
    disp_drv.draw_buf   = &disp_buf;
    disp_drv.flush_cb   = fbdev_flush;  // 将LVGL绘制成功的内容刷新到fb文件中
    disp_drv.hor_res    = DISP_HOR_RES;
    disp_drv.ver_res    = DISP_VER_RES;
    lv_disp_drv_register(&disp_drv);

    // 注册输入驱动
    evdev_init();
    static lv_indev_drv_t indev_drv_1;
    lv_indev_drv_init(&indev_drv_1); /*Basic initialization*/
    indev_drv_1.type = LV_INDEV_TYPE_POINTER;

    /*This function will be called periodically (by the library) to get the mouse position and state*/
    indev_drv_1.read_cb = evdev_read;
    lv_indev_t * mouse_indev = lv_indev_drv_register(&indev_drv_1);
    /* 触摸屏默认不绘制鼠标指针 
        SHOW_MOUSE_CURSOR 默认为 0
        如果 改为 1
        SHOW_MOUSE_CURSOR 1 ---> 绘制鼠标指针
    */
#if SHOW_MOUSE_CURSOR 
    /*Set a cursor for the mouse*/
    LV_IMG_DECLARE(mouse_cursor_icon)
    lv_obj_t * cursor_obj = lv_img_create(lv_scr_act()); /*Create an image object for the cursor */
    lv_img_set_src(cursor_obj, &mouse_cursor_icon);           /*Set the image source*/
    lv_indev_set_cursor(mouse_indev, cursor_obj);             /*Connect the image  object to the driver*/
#else
    (void)mouse_indev;
#endif

    /*Create the application's initial screen*/
    // 创建界面 
    // app_ui_init();

    /*Handle LitlevGL tasks (tickless mode)*/
    printf("LVGL 8.2: %dx%d, %d bpp, framebuffer=%s, touch=%s\n",
           DISP_HOR_RES, DISP_VER_RES, LV_COLOR_DEPTH, FBDEV_PATH, EVDEV_NAME);
    fflush(stdout);

    // Test_init();
    // Test_img();
    // Test_font();
    // SquareLine 导出界面的入口，在显示和输入驱动注册后调用一次。
    // ui_init();


    // ink_app_init();
    // Test_Index_init();

    // 进程主循环
    while(running) {
        lv_timer_handler();     // LVGL 处理定时器,动画, 重绘制, 输入
        usleep(5000);
    }
    // 退出进程
    fbdev_exit();
    return 0;
}

/*Set in lv_conf.h as `LV_TICK_CUSTOM_SYS_TIME_EXPR`*/
uint32_t custom_tick_get(void)
{
    struct timespec now;
    clock_gettime(CLOCK_MONOTONIC, &now);
    return (uint32_t)((uint64_t)now.tv_sec * 1000U + now.tv_nsec / 1000000U);
}
