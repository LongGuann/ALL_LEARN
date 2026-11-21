/* Native desktop preview and headless verification of the actual LVGL UI. */
#include "app/ink_app.h"
#include "app/ink_model.h"
#include "app/ink_remote.h"
#include "lvgl/src/extra/libs/png/lodepng.h"
#include <X11/Xlib.h>
#include <X11/Xutil.h>
#include <X11/keysym.h>
#include <assert.h>
#include <locale.h>
#include <signal.h>
#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <time.h>
#include <unistd.h>

#define WIDTH 1024
#define HEIGHT 600

static lv_color_t draw_buffer[WIDTH * 64];
static lv_color_t pixels[WIDTH * HEIGHT];
static bool manual_clock;
static uint32_t simulated_ms = 100;
static bool frame_dirty;
static int pointer_x, pointer_y;
static bool pointer_down;
static volatile sig_atomic_t running = 1;

uint32_t custom_tick_get(void)
{
    if(manual_clock) return simulated_ms;
    struct timespec now;
    clock_gettime(CLOCK_MONOTONIC, &now);
    return (uint32_t)((uint64_t)now.tv_sec * 1000U + now.tv_nsec / 1000000U);
}

static void flush(lv_disp_drv_t * drv, const lv_area_t * area, lv_color_t * colors)
{
    for(int y = area->y1; y <= area->y2; ++y) {
        for(int x = area->x1; x <= area->x2; ++x) {
            if(x >= 0 && x < WIDTH && y >= 0 && y < HEIGHT) pixels[y * WIDTH + x] = *colors;
            ++colors;
        }
    }
    frame_dirty = true;
    lv_disp_flush_ready(drv);
}

static void read_pointer(lv_indev_drv_t * drv, lv_indev_data_t * data)
{
    (void)drv;
    data->point.x = pointer_x;
    data->point.y = pointer_y;
    data->state = pointer_down ? LV_INDEV_STATE_PR : LV_INDEV_STATE_REL;
}

static void settle(void)
{
    if(manual_clock) simulated_ms += 50;
    ink_app_refresh();
    lv_timer_handler();
    ink_app_refresh();
    lv_refr_now(NULL);
}

static void click(const char * name)
{
    lv_obj_t * obj = ink_app_control(name);
    if(!obj || lv_obj_has_state(obj, LV_STATE_DISABLED)) {
        fprintf(stderr, "Control missing or disabled: %s\n", name);
        exit(2);
    }
    lv_event_send(obj, LV_EVENT_CLICKED, NULL);
    settle();
}

static void tap(int x, int y)
{
    pointer_x = x; pointer_y = y;
    pointer_down = true;
    settle();
    pointer_down = false;
    settle();
}

static void save_png(const char * path)
{
    settle();
    unsigned char * rgba = malloc(WIDTH * HEIGHT * 4);
    assert(rgba);
    for(unsigned i = 0; i < WIDTH * HEIGHT; ++i) {
        rgba[i * 4] = pixels[i].ch.red;
        rgba[i * 4 + 1] = pixels[i].ch.green;
        rgba[i * 4 + 2] = pixels[i].ch.blue;
        rgba[i * 4 + 3] = 255;
    }
    unsigned char * png = NULL;
    size_t png_size = 0;
    unsigned error = lodepng_encode32(&png, &png_size, rgba, WIDTH, HEIGHT);
    free(rgba);
    if(error) { fprintf(stderr, "PNG error: %s\n", lodepng_error_text(error)); exit(1); }
    FILE * file = fopen(path, "wb");
    if(!file) { perror(path); lv_mem_free(png); exit(1); }
    bool written = fwrite(png, 1, png_size, file) == png_size;
    if(fclose(file)) written = false;
    lv_mem_free(png);
    if(!written) { fprintf(stderr, "Could not write PNG: %s\n", path); exit(1); }
    printf("Rendered %s\n", path);
}

static void render_pages(const char * directory)
{
    if(mkdir(directory, 0755) && access(directory, W_OK)) { perror(directory); exit(1); }
    const char * names[] = {"01_今日概览", "02_任务清单", "03_智能录入", "04_墨水屏预览", "05_设备与同步"};
    for(unsigned i = 0; i < INK_PAGE_COUNT; ++i) {
        ink_app_show(i);
        settle();
        if(i == INK_PAGE_ASSISTANT) click("ai-propose");
        if(i == INK_PAGE_PAPER) {
            click("paper-sync");
            for(unsigned j = 0; j < 3; ++j) { simulated_ms += 850; settle(); }
        }
        char path[1024];
        snprintf(path, sizeof(path), "%s/%s.png", directory, names[i]);
        save_png(path);
    }
    ink_app_show(INK_PAGE_TASKS);
    settle();
    click("task-new");
    click("editor-template");
    char path[1024];
    snprintf(path, sizeof(path), "%s/06_新建任务.png", directory);
    save_png(path);
    click("editor-cancel");
    for(unsigned layout = 0; layout < INK_PAPER_COUNT; ++layout) {
        ink_model_paper_layout(layout);
        ink_app_show(INK_PAGE_PAPER); settle();
        snprintf(path, sizeof(path), "%s/%02u_墨水屏_%s.png", directory, layout + 7, ink_model_paper_name(layout));
        save_png(path);
    }
    ink_app_show(INK_PAGE_OVERVIEW);
    settle();
}

static void test_model(void)
{
    ink_model_init();
    const ink_model_t * m = ink_model_get();
    assert(m->count == 6 && m->version == 1);
    assert(ink_model_add("", 0, false) == INK_INVALID);
    assert(ink_model_add("   ", 0, false) == INK_INVALID);
    assert(ink_model_add("\xED\xA0\x80", 0, false) == INK_INVALID);
    assert(ink_model_add("test", 123, false) == INK_INVALID);
    assert(ink_model_toggle(9999) == INK_NOT_FOUND);
    assert(ink_model_propose(ink_model_example(1), 100) == INK_OK);
    assert(m->count == 6); /* Preview never writes. */
    assert(ink_model_confirm(200) == INK_OK);
    assert(m->count == 8 && m->version == 2);
    assert(ink_model_confirm(201) == INK_ALREADY_CONFIRMED);
    assert(m->count == 8);
    assert(ink_model_propose(ink_model_example(0), 300) == INK_OK);
    assert(ink_model_toggle(1) == INK_OK);
    assert(ink_model_confirm(400) == INK_CONFLICT);
    assert(m->count == 8);
    assert(ink_model_propose(ink_model_example(0), 500) == INK_OK);
    assert(ink_model_confirm(600500) == INK_EXPIRED);
    assert(ink_model_propose("unsupported input", 0) == INK_INVALID);
    assert(ink_model_propose(ink_model_example(2), 0) == INK_OK);
    assert(m->proposal.items[0].due == 99); /* Vague date isn't invented. */
    while(m->count < 49) assert(ink_model_add("capacity test", 99, false) == INK_OK);
    assert(ink_model_propose(ink_model_example(1), 0) == INK_OK);
    assert(ink_model_confirm(1) == INK_FULL);
    assert(m->count == 49); /* Batch must be atomic at capacity. */
    assert(ink_model_add("last slot", 99, false) == INK_OK);
    assert(ink_model_add("overflow", 99, false) == INK_FULL);
    assert(m->count == INK_TASK_CAPACITY);

    ink_model_init();
    ink_frame_t dashboard, tasks;
    ink_model_frame(&dashboard);
    ink_model_paper_layout(INK_PAPER_TASKS);
    ink_model_frame(&tasks);
    assert(tasks.hash != dashboard.hash);
    assert(ink_model_sync(0) == INK_OK);
    ink_model_tick(800); ink_model_tick(1600); ink_model_tick(2400);
    ink_model_paper_layout(INK_PAPER_NOTE);
    assert(m->displayed_frame.layout == INK_PAPER_TASKS);
    assert(ink_model_sync(3200) == INK_OK);
    ink_model_tick(4000); ink_model_tick(4800); ink_model_tick(5600);
    assert(m->displayed_frame.layout == INK_PAPER_NOTE);

    ink_model_init();
    assert(ink_model_sync(0) == INK_OK);
    assert(ink_model_tick(800) && m->sync_stage == INK_SYNC_DOWNLOADED);
    assert(ink_model_toggle(1) == INK_OK); /* Arrives while the first frame is in flight. */
    assert(ink_model_tick(1600) && m->sync_stage == INK_SYNC_REFRESHING);
    assert(ink_model_tick(2400) && m->refresh_count == 1);
    assert(m->sync_stage == INK_SYNC_SAVED); /* Latest version queued; active frame not interrupted. */
    assert(ink_model_tick(3200));
    assert(ink_model_tick(4000));
    assert(ink_model_tick(4800));
    assert(m->refresh_count == 2 && m->displayed_frame.version == m->version);
    assert(ink_model_sync(4900) == INK_UNCHANGED);
    ink_frame_t last = m->displayed_frame;
    ink_model_offline(true);
    assert(ink_model_toggle(2) == INK_OK);
    assert(ink_model_sync(5000) == INK_OFFLINE);
    assert(m->displayed_frame.hash == last.hash);
    ink_model_offline(false);
    assert(ink_model_sync(5100) == INK_OK);
    assert(ink_model_tick(5900));
    ink_model_offline(true); /* Abort download; valid display remains unchanged. */
    assert(m->displayed_frame.hash == last.hash);
    ink_model_offline(false);
    assert(ink_model_sync(6000) == INK_OK);
    ink_model_tick(6800); ink_model_tick(7600); ink_model_tick(8400);
    assert(m->displayed_frame.version == m->version);
    ink_model_init();
    puts("PASS: validation, 50-task capacity, proposal confirmation/dedup/conflict/expiry, atomic batch, queued sync, unchanged frame, offline cache");
}

static void test_ui(void)
{
    const ink_model_t * m = ink_model_get();
    ink_app_show(INK_PAGE_OVERVIEW); settle();
    tap(647, 350); /* Exercise coordinate hit-testing through LVGL's pointer driver. */
    assert(ink_app_page() == INK_PAGE_TASKS);
    click("task-toggle-1");
    assert(ink_model_task(1)->done);
    click("filter-2");
    assert(ink_app_control("task-toggle-1"));
    click("filter-0");
    tap(923, 86);
    assert(ink_app_control("editor-title"));
    click("editor-template");
    click("editor-save");
    assert(m->count == 7 && !strcmp(ink_model_task(7)->title, "测试墨水屏中文显示"));
    click("page-next");
    click("task-edit-7");
    lv_textarea_set_text(ink_app_control("editor-title"), "edited task");
    click("editor-save");
    assert(!strcmp(ink_model_task(7)->title, "edited task"));
    click("task-edit-7");
    click("editor-delete");
    assert(m->count == 7); /* First click only asks for confirmation. */
    click("editor-delete-confirm");
    assert(m->count == 6 && !ink_model_task(7));
    tap(90, 289);
    assert(ink_app_page() == INK_PAGE_ASSISTANT);
    click("ai-example-1");
    click("ai-propose");
    assert(m->count == 6 && m->proposal.count == 2);
    click("ai-confirm");
    assert(m->count == 8 && m->proposal.confirmed);
    click("ai-view-tasks");
    assert(ink_app_page() == INK_PAGE_TASKS);
    tap(90, 397);
    assert(ink_app_page() == INK_PAGE_DEVICE);
    click("device-offline");
    assert(m->offline);
    click("device-offline");
    assert(!m->offline);
    lv_obj_t * pending_option = ink_app_control("option-pending");
    lv_obj_clear_state(pending_option, LV_STATE_CHECKED);
    lv_event_send(pending_option, LV_EVENT_VALUE_CHANGED, NULL);
    settle();
    assert(!m->pending_only);
    ink_frame_t all_tasks;
    ink_model_frame(&all_tasks);
    assert(all_tasks.count == INK_FRAME_TASKS);
    click("device-sync");
    for(unsigned i = 0; i < 3; ++i) { simulated_ms += 850; settle(); }
    assert(m->has_displayed);
    click("nav-3");
    click("paper-frame-toggle");
    assert(ink_app_page() == INK_PAGE_PAPER);
    click("paper-layout-2");
    assert(m->paper_layout == INK_PAPER_WEEK);
    click("paper-module-1");
    assert(!(m->modules & INK_MODULE_WEATHER));
    for(unsigned i = 0; i < 100; ++i) { ink_app_show(i % INK_PAGE_COUNT); settle(); }
    lv_mem_monitor_t memory;
    lv_mem_monitor(&memory);
    assert(memory.free_size > 1024 * 1024);
    printf("PASS: LVGL navigation, task create/edit/finish/delete confirmation, filters/pagination, batch proposal, offline/sync, 100 page switches; free memory %u bytes\n", (unsigned)memory.free_size);
}

static void stop(int sig) { (void)sig; running = 0; }

static int desktop(void)
{
    Display * display = XOpenDisplay(NULL);
    if(!display) { fprintf(stderr, "Cannot open X11 display. Use --render previews for headless screenshots.\n"); return 1; }
    int screen = DefaultScreen(display);
    Window window = XCreateSimpleWindow(display, RootWindow(display, screen), 0, 0, WIDTH, HEIGHT, 0, 0, 0);
    XStoreName(display, window, "墨序 · ESP32 墨水屏任务终端 / LVGL 本地演示");
    XSelectInput(display, window, ExposureMask | ButtonPressMask | ButtonReleaseMask | PointerMotionMask | KeyPressMask | StructureNotifyMask);
    XSizeHints hints = {.flags = PMinSize | PMaxSize, .min_width = WIDTH, .max_width = WIDTH, .min_height = HEIGHT, .max_height = HEIGHT};
    XSetWMNormalHints(display, window, &hints);
    Atom quit = XInternAtom(display, "WM_DELETE_WINDOW", False);
    XSetWMProtocols(display, window, &quit, 1);
    XMapWindow(display, window);
    GC gc = XCreateGC(display, window, 0, NULL);
    char * image_data = calloc(WIDTH * HEIGHT, 4);
    XImage * image = XCreateImage(display, DefaultVisual(display, screen), DefaultDepth(display, screen), ZPixmap, 0, image_data, WIDTH, HEIGHT, 32, 0);
    if(!image) { free(image_data); XCloseDisplay(display); return 1; }
    signal(SIGINT, stop); signal(SIGTERM, stop);
    while(running) {
        while(XPending(display)) {
            XEvent event;
            XNextEvent(display, &event);
            if(event.type == ClientMessage && (Atom)event.xclient.data.l[0] == quit) running = 0;
            if(event.type == Expose) frame_dirty = true;
            if(event.type == ButtonPress || event.type == ButtonRelease) {
                pointer_x = event.xbutton.x;
                pointer_y = event.xbutton.y;
                if(event.xbutton.button == Button1) pointer_down = event.type == ButtonPress;
            }
            if(event.type == MotionNotify) { pointer_x = event.xmotion.x; pointer_y = event.xmotion.y; }
            if(event.type == KeyPress) {
                char chars[64]; KeySym key;
                int length = XLookupString(&event.xkey, chars, sizeof(chars) - 1, &key, NULL);
                lv_obj_t * area = ink_app_textarea();
                if(area) {
                    if(key == XK_BackSpace) lv_textarea_del_char(area);
                    else if(key == XK_Left) lv_textarea_cursor_left(area);
                    else if(key == XK_Right) lv_textarea_cursor_right(area);
                    else if(length > 0 && (unsigned char)chars[0] >= 32) { chars[length] = 0; lv_textarea_add_text(area, chars); }
                }
            }
        }
        lv_timer_handler();
        if(frame_dirty) {
            /* X11 on this Linux host uses the same BGRX layout as LV_COLOR_DEPTH=32. */
            memcpy(image->data, pixels, sizeof(pixels));
            XPutImage(display, window, gc, image, 0, 0, 0, 0, WIDTH, HEIGHT);
            XFlush(display);
            frame_dirty = false;
        }
        usleep(5000);
    }
    XDestroyImage(image);
    XFreeGC(display, gc);
    XDestroyWindow(display, window);
    XCloseDisplay(display);
    return 0;
}

int main(int argc, char ** argv)
{
    setlocale(LC_ALL, "");
    /* Match the reference timezone in the thesis task plan. */
    setenv("TZ", "Asia/Shanghai", 1);
    tzset();
    manual_clock = argc > 1;
    if(argc > 1 && !strcmp(argv[1], "--self-test")) test_model();
    lv_init();
    static lv_disp_draw_buf_t draw;
    lv_disp_draw_buf_init(&draw, draw_buffer, NULL, WIDTH * 64);
    static lv_disp_drv_t display;
    lv_disp_drv_init(&display);
    display.hor_res = WIDTH; display.ver_res = HEIGHT;
    display.draw_buf = &draw; display.flush_cb = flush;
    lv_disp_drv_register(&display);
    static lv_indev_drv_t input;
    lv_indev_drv_init(&input);
    input.type = LV_INDEV_TYPE_POINTER; input.read_cb = read_pointer;
    lv_indev_drv_register(&input);
    ink_app_init();
    settle();
    if(argc > 1 && !strcmp(argv[1], "--self-test")) { test_ui(); return 0; }
    if(argc > 1 && !strcmp(argv[1], "--render")) { render_pages(argc > 2 ? argv[2] : "previews"); return 0; }
    if(argc > 2 && !strcmp(argv[1], "--cache-shot")) {
        if(!ink_remote_status()->has_frame) { fputs("No valid offline cache\n", stderr); return 1; }
        ink_app_show(INK_PAGE_PAPER); settle(); save_png(argv[2]); return 0;
    }
    if(argc > 2 && !strcmp(argv[1], "--remote-cycle")) {
        mkdir(argv[2], 0755);
        for(unsigned layout = 0; layout < 4; ++layout) {
            uint32_t prior = 0;
            bool requested = false, received = false;
            for(unsigned attempt = 0; attempt < 100; ++attempt) {
                usleep(100000); settle();
                const ink_remote_status_t * remote = ink_remote_status();
                if(remote->online && remote->has_frame && !requested) {
                    prior = remote->version;
                    ink_remote_select(layout); requested = true;
                }
                if(requested && remote->version > prior && remote->layout == layout) {
                    char path[1024]; snprintf(path, sizeof(path), "%s/remote-%u.png", argv[2], layout);
                    ink_app_show(INK_PAGE_PAPER); settle(); save_png(path); received = true; break;
                }
            }
            if(!received) { fprintf(stderr, "Remote layout %u failed: %s\n", layout, ink_remote_status()->error); return 1; }
        }
        return 0;
    }
    if(argc > 2 && !strcmp(argv[1], "--remote-shot")) {
        for(unsigned i = 0; i < 100; ++i) {
            usleep(100000); settle();
            if(ink_remote_status()->online && ink_remote_status()->has_frame) {
                ink_app_show(INK_PAGE_PAPER); settle();
                save_png(argv[2]);
                printf("HTTP preview received: version=%u layout=%u\n", ink_remote_status()->version, ink_remote_status()->layout);
                return 0;
            }
        }
        fprintf(stderr, "Remote preview failed: %s\n", ink_remote_status()->error);
        return 1;
    }
    if(argc > 1) { fprintf(stderr, "Usage: %s [--render directory | --self-test]\n", argv[0]); return 1; }
    return desktop();
}
