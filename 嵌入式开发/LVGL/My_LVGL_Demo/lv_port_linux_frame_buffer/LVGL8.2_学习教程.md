# LVGL 8.2 学习教程：最小框架、常用控件与上板调试

> 工程目录：`My_LVGL_Demo/lv_port_linux_frame_buffer`
>
> 目标板：RK3568（aarch64，Linux 4.19，Buildroot）
>
> 显示：`/dev/fb0`，1024×600，32 bpp；触摸：`/dev/input/event6`（Goodix）
>
> LVGL 版本：**8.2.0**（本文所有 API 已对照本工程 `lvgl/` 源码核对）
>
> 更新日期：2026-11-10
>
> 注意：本文只适用于 LVGL 8.2。网上大量示例是 9.x，函数名和对象类型已经变化，不能直接照抄（见第 12 节）。

---

## 目录

1. [30 秒上手](#1-30-秒上手)
2. [工程结构与分层](#2-工程结构与分层)
3. [程序启动流程](#3-程序启动流程)
4. [最小界面：逐段理解 app_ui.c](#4-最小界面逐段理解-app_uic)
5. [LVGL 核心机制](#5-lvgl-核心机制)
6. [常用控件手册](#6-常用控件手册)
7. [字体与图片](#7-字体与图片)
8. [lv_conf.h 关键配置](#8-lv_confh-关键配置)
9. [Makefile 与构建](#9-makefile-与构建)
10. [上板运行与故障排查](#10-上板运行与故障排查)
11. [学习路线与练习](#11-学习路线与练习)
12. [常用 API 速查](#12-常用-api-速查)
13. [LVGL 8.2 与 9.x 的差异](#13-lvgl-82-与-9x-的差异)
14. [附录 A：当前 app_ui.c 全文](#附录-a当前-app_uic-全文)
15. [附录 B：本次改造与排障记录](#附录-b本次改造与排障记录)

---

## 1. 30 秒上手

### 改哪里

| 你想做的事情 | 修改位置 |
| --- | --- |
| 改界面、加控件、加页面 | `ui/app_ui.c`（必要时新增 `ui/*.c`） |
| 加字体、开功能、调内存 | `lv_conf.h` |
| 改分辨率、驱动注册、输入方式 | `main.c` |
| 换屏幕/触摸设备节点 | `lv_drv_conf.h` |
| 加源文件 | `Makefile`（当前 `ui/*.c` 已自动收集，通常不用改） |
| 改 LVGL 库本身 | 不要改 `lvgl/`、`lv_drivers/` |

### 编译、部署、运行

```bash
cd '/home/longguan/Desktop/Project mamenage/ALL_LEARN/Learn/嵌入式开发/LVGL/My_LVGL_Demo/lv_port_linux_frame_buffer'

make -j4
cp demo /srv/rk3568-share/lvgl-v8.2/demo
```

开发板上：

```bash
cd /mnt/nfs/lvgl-v8.2
./demo
```

按 `Ctrl+C` 退出（程序已注册 SIGINT/SIGTERM，会正常关闭 framebuffer）。

### 三条铁律

1. **同一时间只能有一个程序直接写 `/dev/fb0`**。旧的 `./demo` 没退出时，你再启动新的，两个程序会互相覆盖，屏幕可能一直显示旧画面。
2. **每次重新运行前先确认旧进程已退出**：`ps -C demo -o pid,ppid,etime,args`。
3. **不要在 LVGL 回调里 `sleep()`、死循环或开线程操作控件**。所有 LVGL 调用都在主线程完成。

---

## 2. 工程结构与分层

```text
lv_port_linux_frame_buffer/
├── main.c                 # 移植层：初始化 LVGL、fbdev、evdev，跑主循环
├── app_tick.h             # 1 ms 时钟声明（LV_TICK_CUSTOM 使用）
├── mouse_cursor_icon.c    # 鼠标指针图片（触摸屏默认不显示）
├── ui/                    # ★ 你的应用层
│   ├── app_ui.h           # 对外只暴露 app_ui_init()
│   └── app_ui.c           # 界面代码：控件、样式、事件
├── lvgl/                  # LVGL 8.2 库源码（第三方，不改）
├── lv_drivers/            # fbdev / evdev 驱动（第三方，不改）
├── lv_conf.h              # LVGL 功能配置
├── lv_drv_conf.h          # 驱动配置（FBDEV_PATH、EVDEV_NAME）
├── Makefile               # 交叉编译、静态链接
├── build/                 # 编译中间文件（可删除）
├── demo                   # 编译产物（ARM aarch64 静态程序）
├── RK3568编译与运行说明.md
└── LVGL8.2_学习教程.md    # 本文
```

分层的意义：

```text
应用层  ui/app_ui.c            只关心“画什么、怎么交互”
   ↓
配置层  lv_conf.h              只关心“开启哪些能力、内存多大”
   ↓
移植层  main.c / lv_drv_conf.h 只关心“显示和触摸怎么接”
   ↓
库      lvgl/ + lv_drivers/    官方代码，不改
```

这样以后升级 LVGL 或换板子，应用代码可以整体搬走。

---

## 3. 程序启动流程

`main()` 的步骤（对应 `main.c`）：

1. **注册退出信号**：`SIGINT`/`SIGTERM` 把 `running` 置 0，主循环退出。
2. **`lv_init()`**：初始化 LVGL 内核、内存、定时器。
3. **`fbdev_init()`**：打开 `/dev/fb0`，读取分辨率、bpp、行跨度。
4. **校验分辨率**：本工程要求 1024×600，不一致就报错退出。
5. **准备绘制缓冲**：

   ```c
   static lv_color_t buf[DISP_BUF_SIZE];   /* 1024*600 个像素 */
   static lv_disp_draw_buf_t disp_buf;
   lv_disp_draw_buf_init(&disp_buf, buf, NULL, DISP_BUF_SIZE);
   ```

   这是单缓冲、整屏大小。32 bpp 下约占 2.4 MB（BSS，不占栈）。

6. **注册显示驱动**：

   ```c
   static lv_disp_drv_t disp_drv;
   lv_disp_drv_init(&disp_drv);
   disp_drv.draw_buf = &disp_buf;
   disp_drv.flush_cb = fbdev_flush;        /* 把 LVGL 画好的区域刷到 fb */
   disp_drv.hor_res  = DISP_HOR_RES;
   disp_drv.ver_res  = DISP_VER_RES;
   lv_disp_drv_register(&disp_drv);
   ```

7. **注册输入驱动**：

   ```c
   evdev_init();
   static lv_indev_drv_t indev_drv;
   lv_indev_drv_init(&indev_drv);
   indev_drv.type = LV_INDEV_TYPE_POINTER;
   indev_drv.read_cb = evdev_read;
   lv_indev_t * mouse_indev = lv_indev_drv_register(&indev_drv);
   ```

   触摸屏默认不画鼠标指针（`SHOW_MOUSE_CURSOR 0`）；用鼠标调试时改成 1。

8. **创建界面**：

   ```c
   app_ui_init();
   ```

9. **主循环**：

   ```c
   while(running) {
       lv_timer_handler();   /* LVGL 处理定时器、动画、重绘、输入 */
       usleep(5000);         /* 约 5 ms 一次，别写死循环不返回 */
   }
   ```

10. **退出**：`fbdev_exit()` 释放 framebuffer。

### 时钟从哪来

`lv_conf.h` 中：

```c
#define LV_TICK_CUSTOM 1
#define LV_TICK_CUSTOM_INCLUDE "app_tick.h"
#define LV_TICK_CUSTOM_SYS_TIME_EXPR (custom_tick_get())
```

`custom_tick_get()` 在 `main.c` 底部，用 `CLOCK_MONOTONIC` 返回毫秒。LVGL 的定时器、动画、超时都依赖它。

### 想改分辨率

改 `main.c` 顶部：

```c
#define DISP_HOR_RES 1024
#define DISP_VER_RES 600
```

同步确认 `/dev/fb0` 实际分辨率一致（板上执行 `fbset` 或 `cat /sys/class/graphics/fb0/virtual_size`）。缓冲数组按这个尺寸静态分配，改大要确认内存足够。

---

## 4. 最小界面：逐段理解 app_ui.c

当前界面结构：

```text
scr（活动屏幕）
└── panel（460×320，flex 纵向排列，居中）
    ├── title    "LVGL 8.2 Minimal Starter"
    ├── hint     "Edit ui/app_ui.c to build your own UI"
    ├── counter  "Clicked: 0"（橙色）
    ├── btn      "Click me ! !"
    ├── slider   0~100，初始 30
    └── bar      与 slider 联动
```

### 4.1 创建控件三步曲

```c
lv_obj_t * obj = lv_xxx_create(parent);  /* 1. 创建，parent 决定挂在哪 */
lv_xxx_set_yyy(obj, ...);                /* 2. 设置内容/大小/位置/样式 */
lv_obj_add_event_cb(obj, cb, LV_EVENT_..., user_data);  /* 3. 需要交互时加回调 */
```

- `parent` 是父对象，可以是屏幕、容器或另一个控件。
- 删除父对象时，子对象一起删除。
- `lv_obj_*` 是所有控件通用的 API（位置、大小、样式、事件、标志位）。
- `lv_<widget>_*` 是控件专属 API。

### 4.2 屏幕、容器与布局

```c
lv_obj_t * scr = lv_scr_act();                 /* 当前活动屏幕 */
lv_obj_t * panel = lv_obj_create(scr);         /* 普通容器对象 */
lv_obj_set_size(panel, 460, 320);
lv_obj_center(panel);                          /* 居中 */

lv_obj_set_flex_flow(panel, LV_FLEX_FLOW_COLUMN);   /* 子控件纵向排列 */
lv_obj_set_flex_align(panel, LV_FLEX_ALIGN_CENTER,  /* 主轴居中 */
                      LV_FLEX_ALIGN_CENTER,         /* 交叉轴居中 */
                      LV_FLEX_ALIGN_CENTER);
lv_obj_set_style_pad_all(panel, 24, 0);        /* 内边距 */
lv_obj_set_style_pad_row(panel, 18, 0);        /* 行间距 */
```

`lv_obj_create(NULL)` 会创建一个**独立屏幕**（不是子控件），用于多页面。

### 4.3 样式

两种写法：

```c
/* 写法一：直接给对象设置局部样式（最常用） */
lv_obj_set_style_bg_color(panel, lv_color_hex(0x1B2430), 0);
lv_obj_set_style_border_width(panel, 0, 0);
lv_obj_set_style_radius(panel, 12, 0);

/* 写法二：共享样式对象（多个控件复用） */
static lv_style_t style_card;
lv_style_init(&style_card);
lv_style_set_bg_color(&style_card, lv_color_hex(0x1B2430));
lv_style_set_radius(&style_card, 12);
lv_obj_add_style(panel, &style_card, 0);
```

最后一个参数是**选择器**：

- `0` 等价于 `LV_PART_MAIN | LV_STATE_DEFAULT`。
- 部件：`LV_PART_MAIN`、`LV_PART_INDICATOR`、`LV_PART_KNOB`、`LV_PART_SCROLLBAR` 等。
- 状态：`LV_STATE_PRESSED`、`LV_STATE_CHECKED`、`LV_STATE_DISABLED`、`LV_STATE_FOCUSED`。
- 部件和状态可以按位或：`LV_PART_INDICATOR | LV_STATE_PRESSED`。

注意：`lv_style_t` 必须活得和控件一样久，通常写成 `static` 或全局，不能放在函数里当普通局部变量后离开作用域。

### 4.4 事件与 user_data

按钮回调：

```c
static uint32_t click_count;

static void on_click(lv_event_t * e)
{
    lv_obj_t * counter = lv_event_get_user_data(e);  /* 注册时传入的 counter 标签 */

    click_count++;
    lv_label_set_text_fmt(counter, "Clicked: %u", (unsigned)click_count);
}

/* 注册 */
lv_obj_add_event_cb(btn, on_click, LV_EVENT_CLICKED, counter);
```

关键函数：

| 函数 | 作用 |
| --- | --- |
| `lv_event_get_code(e)` | 事件类型，如 `LV_EVENT_CLICKED` |
| `lv_event_get_target(e)` | 触发事件的对象（通常是控件本身） |
| `lv_event_get_current_target(e)` | 当前正在处理事件的对象（事件冒泡时可能不同） |
| `lv_event_get_user_data(e)` | 注册回调时传入的 `user_data` |
| `lv_event_get_param(e)` | 事件参数，不同事件含义不同 |

`user_data` 是你自己的任意指针，用来避免全局变量。一个控件可以注册多个回调，也可以注册同一个回调处理多个事件。

### 4.5 滑块联动进度条

```c
static void on_slider_changed(lv_event_t * e)
{
    lv_obj_t * slider = lv_event_get_target(e);
    lv_obj_t * bar    = lv_event_get_user_data(e);

    lv_bar_set_value(bar, lv_slider_get_value(slider), LV_ANIM_OFF);
}

/* 创建滑块 */
lv_obj_t * slider = lv_slider_create(panel);
lv_obj_set_width(slider, 220);
lv_slider_set_range(slider, 0, 100);
lv_slider_set_value(slider, 30, LV_ANIM_OFF);

/* 创建进度条（必须在注册回调之前） */
lv_obj_t * bar = lv_bar_create(panel);
lv_obj_set_size(bar, 220, 16);
lv_bar_set_value(bar, 30, LV_ANIM_OFF);

/* 用户拖动滑块时触发 VALUE_CHANGED */
lv_obj_add_event_cb(slider, on_slider_changed, LV_EVENT_VALUE_CHANGED, bar);
```

### 4.6 小练习

1. 把标题改成你自己的名字，颜色改成绿色。
2. 在计数标签右边加一个 `lv_switch`，切换时把计数清零。
3. 给滑块下面再加一个百分比标签，拖动时显示 `30%`。
4. 把面板高度从 320 改成 420，观察布局。

---

## 5. LVGL 核心机制

### 5.1 对象与对象树

- 所有控件都是 `lv_obj_t *`，组成一棵树。
- 根是屏幕；屏幕也是 `lv_obj_t`，用 `lv_obj_create(NULL)` 创建。
- `lv_obj_get_child_cnt(obj)` 取子对象数量，`lv_obj_get_child(obj, i)` 取第 i 个子对象。
- `lv_obj_del(obj)` 删除对象及其所有子对象；`lv_obj_del_async(obj)` 延迟到安全时机删除（回调里删自己时用）。
- `lv_obj_clean(obj)` 删除所有子对象，保留自己。

### 5.2 坐标、大小与对齐

```c
lv_obj_set_pos(obj, x, y);
lv_obj_set_size(obj, w, h);
lv_obj_set_width(obj, 200);
lv_obj_set_height(obj, LV_PCT(50));   /* 父对象高度的 50% */

lv_obj_center(obj);                              /* 居中 */
lv_obj_align(obj, LV_ALIGN_TOP_MID, 0, 20);      /* 顶部居中，下移 20 */
lv_obj_align_to(obj, ref, LV_ALIGN_OUT_RIGHT_MID, 10, 0);  /* 相对另一个对象 */
```

常用对齐枚举：

`LV_ALIGN_TOP_LEFT`、`TOP_MID`、`TOP_RIGHT`、`LEFT_MID`、`CENTER`、`RIGHT_MID`、`BOTTOM_LEFT`、`BOTTOM_MID`、`BOTTOM_RIGHT`，以及 `LV_ALIGN_OUT_*` 系列（放在参考对象外侧）。

百分比：`lv_pct(50)` 或宏 `LV_PCT(50)`。

### 5.3 样式与状态

- 默认主题会给标准控件一套外观（颜色、圆角、按下效果）。
- `lv_obj_set_style_xxx` 是局部覆盖，优先级高于主题。
- 状态样式只在该状态生效：

```c
lv_obj_set_style_bg_color(btn, lv_color_hex(0x1565C0), LV_STATE_PRESSED);
lv_obj_set_style_bg_color(btn, lv_color_hex(0x777777), LV_STATE_DISABLED);
```

常用状态：`LV_STATE_DEFAULT`、`PRESSED`、`CHECKED`、`DISABLED`、`FOCUSED`、`EDITED`、`HOVERED`、`SCROLLED`。

常用部件：

| 控件 | 部件 |
| --- | --- |
| 按钮 | `LV_PART_MAIN` |
| 滑块 | `LV_PART_MAIN`（轨道）、`LV_PART_INDICATOR`（已滑过部分）、`LV_PART_KNOB`（圆点） |
| 进度条 | `LV_PART_MAIN`、`LV_PART_INDICATOR` |
| 开关 | `LV_PART_MAIN`、`LV_PART_INDICATOR`、`LV_PART_KNOB` |
| 弧形 | `LV_PART_MAIN`、`LV_PART_INDICATOR`、`LV_PART_KNOB` |

### 5.4 事件

注册：

```c
lv_obj_add_event_cb(obj, cb, LV_EVENT_CLICKED, user_data);
```

移除：

```c
lv_obj_remove_event_cb(obj, cb);
lv_obj_remove_event_cb_with_user_data(obj, cb, user_data);
```

常用事件码：

| 事件码 | 触发时机 |
| --- | --- |
| `LV_EVENT_PRESSED` | 按下 |
| `LV_EVENT_PRESSING` | 持续按住（每周期触发） |
| `LV_EVENT_RELEASED` | 松开 |
| `LV_EVENT_CLICKED` | 点击（按下后在同对象松开） |
| `LV_EVENT_LONG_PRESSED` | 长按 |
| `LV_EVENT_VALUE_CHANGED` | 值变化（滑块、开关、下拉框、表格等） |
| `LV_EVENT_READY` | 键盘确认 |
| `LV_EVENT_CANCEL` | 键盘取消/关闭 |
| `LV_EVENT_FOCUSED` / `LV_EVENT_DEFOCUSED` | 获得/失去焦点 |
| `LV_EVENT_SCROLL` | 滚动 |
| `LV_EVENT_INSERT` | 文本框插入字符 |
| `LV_EVENT_DRAW_MAIN` / `LV_EVENT_DRAW_POST` | 自定义绘制 |

事件默认从子对象向父对象冒泡需要显式开启：

```c
lv_obj_add_flag(obj, LV_OBJ_FLAG_EVENT_BUBBLE);
```

### 5.5 Flex 布局

```c
lv_obj_set_flex_flow(container, LV_FLEX_FLOW_COLUMN);  /* 纵向 */
/* 可选：ROW、ROW_WRAP、COLUMN_WRAP、ROW_REVERSE、COLUMN_REVERSE */

lv_obj_set_flex_align(container,
                      LV_FLEX_ALIGN_CENTER,   /* 主轴对齐 */
                      LV_FLEX_ALIGN_CENTER,   /* 交叉轴对齐 */
                      LV_FLEX_ALIGN_CENTER);  /* 轨道对齐 */

lv_obj_set_style_pad_row(container, 12, 0);   /* 行间距 */
lv_obj_set_style_pad_column(container, 12, 0);/* 列间距 */

lv_obj_set_flex_grow(child, 1);               /* 子控件占据剩余空间 */
```

主轴对齐可选：`START`、`END`、`CENTER`、`SPACE_EVENLY`、`SPACE_AROUND`、`SPACE_BETWEEN`。

### 5.6 Grid 布局

```c
static lv_coord_t col_dsc[] = {100, LV_GRID_FR(1), LV_GRID_TEMPLATE_LAST};
static lv_coord_t row_dsc[] = {50, LV_GRID_FR(1), LV_GRID_TEMPLATE_LAST};

lv_obj_set_grid_dsc_array(container, col_dsc, row_dsc);

/* 参数：水平对齐、列号、跨列数、垂直对齐、行号、跨行数 */
lv_obj_set_grid_cell(child,
                     LV_GRID_ALIGN_STRETCH, 0, 1,
                     LV_GRID_ALIGN_STRETCH, 0, 1);
```

`LV_GRID_FR(1)` 表示占剩余空间的一份；描述数组必须以 `LV_GRID_TEMPLATE_LAST` 结尾。数组必须是 `static` 或全局，LVGL 只保存指针。

### 5.7 定时器

LVGL 的定时器由 `lv_timer_handler()` 驱动，不需要自己开线程：

```c
static void clock_cb(lv_timer_t * t)
{
    lv_obj_t * label = t->user_data;
    static uint32_t sec;

    sec++;
    lv_label_set_text_fmt(label, "uptime: %u s", (unsigned)sec);
}

lv_timer_t * timer = lv_timer_create(clock_cb, 1000, label);  /* 每 1000 ms */
lv_timer_set_repeat_count(timer, -1);   /* -1 = 无限次；1 = 只执行一次 */
/* lv_timer_pause(timer); lv_timer_resume(timer); lv_timer_del(timer); */
```

注意：回调里不要做耗时操作，否则会拖慢整个 UI。需要“延时执行一次”可以用一次性的 `lv_timer`，不要在回调里 `sleep()`。

### 5.8 动画

```c
lv_anim_t a;
lv_anim_init(&a);
lv_anim_set_var(&a, obj);
lv_anim_set_values(&a, 0, 200);                 /* 从 0 到 200 */
lv_anim_set_time(&a, 600);                      /* 600 ms */
lv_anim_set_exec_cb(&a, (lv_anim_exec_xcb_t)lv_obj_set_x);
lv_anim_set_path_cb(&a, lv_anim_path_ease_out); /* 缓动曲线 */
lv_anim_start(&a);
```

常用路径：`lv_anim_path_linear`、`lv_anim_path_ease_in`、`lv_anim_path_ease_out`、`lv_anim_path_ease_in_out`、`lv_anim_path_overshoot`、`lv_anim_path_bounce`。

`lv_anim_set_playback_time` 可以加回放；`lv_anim_set_repeat_count` 设置重复次数（`LV_ANIM_REPEAT_INFINITE` 为无限）。

### 5.9 多页面（屏幕）

```c
static lv_obj_t * page1;
static lv_obj_t * page2;

static lv_obj_t * create_page(const char * title)
{
    lv_obj_t * scr = lv_obj_create(NULL);   /* NULL = 独立屏幕 */
    lv_obj_set_style_bg_color(scr, lv_color_hex(0x0F1720), 0);

    lv_obj_t * label = lv_label_create(scr);
    lv_label_set_text(label, title);
    lv_obj_center(label);
    return scr;
}

static void goto_page2(lv_event_t * e)
{
    lv_scr_load_anim(page2, LV_SCR_LOAD_ANIM_MOVE_LEFT, 300, 0, false);
}

void app_ui_init(void)
{
    page1 = lv_scr_act();
    page2 = create_page("Second page");

    lv_obj_t * btn = lv_btn_create(page1);
    lv_obj_center(btn);
    lv_obj_add_event_cb(btn, goto_page2, LV_EVENT_CLICKED, NULL);
}
```

切换 API：

- `lv_scr_load(scr)`：立即切换。
- `lv_scr_load_anim(scr, anim, time, delay, auto_del)`：带动画切换。
  - `anim`：`LV_SCR_LOAD_ANIM_MOVE_LEFT/RIGHT/TOP/BOTTOM`、`OVER_*`、`FADE_ON`、`NONE` 等。
  - `auto_del = false`：旧页面保留，可以切回来；`true`：动画结束后自动删除旧页面。

注意：`lv_scr_act()` 只返回当前屏幕。创建第二页不会自动显示，需要 `lv_scr_load`。

### 5.10 输入与线程

- 当前工程使用 `evdev` 触摸作为 `LV_INDEV_TYPE_POINTER`。
- `lv_timer_handler()` 内部会周期性调用 `evdev_read` 读取触摸事件。
- 整个程序是单线程的；不要在其他线程里调用 LVGL API。
- 如果以后加串口/网络线程，使用 `lv_async_call()` 或消息队列把操作切回主线程。
- 触摸坐标、轴交换、校准在 `lv_drv_conf.h` 配置；本板已验证不需要交换。

---

## 6. 常用控件手册

通用头文件：

```c
#include "lvgl/lvgl.h"
```

`lvgl.h` 会聚合所有已启用的控件头文件。

通用规律：

| 函数形式 | 作用 |
| --- | --- |
| `lv_<widget>_create(parent)` | 创建控件 |
| `lv_<widget>_set_xxx(obj, ...)` | 设置属性 |
| `lv_<widget>_get_xxx(obj)` | 读取属性 |
| `lv_obj_set_style_xxx(obj, value, selector)` | 设置样式 |
| `lv_obj_add_event_cb(obj, cb, code, data)` | 注册事件 |
| `lv_obj_add_flag` / `lv_obj_clear_flag` | 添加/清除标志位 |

### 6.1 Label（标签）

用途：显示文字，是最基础的控件。

```c
lv_obj_t * label = lv_label_create(panel);
lv_label_set_text(label, "Hello LVGL");
lv_label_set_text_fmt(label, "value = %d", 42);
lv_obj_set_style_text_color(label, lv_color_hex(0x00A8FF), 0);
lv_obj_set_style_text_font(label, &lv_font_montserrat_20, 0);
lv_obj_align(label, LV_ALIGN_CENTER, 0, 0);
```

长文本：

```c
lv_obj_set_width(label, 200);
lv_label_set_long_mode(label, LV_LABEL_LONG_WRAP);   /* 换行 */
/* LV_LABEL_LONG_DOT：末尾省略号 */
/* LV_LABEL_LONG_SCROLL：循环滚动 */
/* LV_LABEL_LONG_SCROLL_CIRCULAR：首尾相接滚动 */
/* LV_LABEL_LONG_CLIP：直接裁剪 */
```

### 6.2 Button（按钮）

```c
static void on_btn(lv_event_t * e)
{
    lv_obj_t * label = lv_event_get_user_data(e);
    lv_label_set_text(label, "clicked!");
}

lv_obj_t * btn = lv_btn_create(panel);
lv_obj_set_size(btn, 160, 48);
lv_obj_add_event_cb(btn, on_btn, LV_EVENT_CLICKED, counter_label);

lv_obj_t * btn_label = lv_label_create(btn);
lv_label_set_text(btn_label, "Click me");
lv_obj_center(btn_label);
```

禁用：

```c
lv_obj_add_state(btn, LV_STATE_DISABLED);
lv_obj_clear_state(btn, LV_STATE_DISABLED);
```

按钮本身没有“文字”属性，文字要单独创建一个 `lv_label` 作为子对象。

### 6.3 Image / Imgbtn（图片、图片按钮）

```c
LV_IMG_DECLARE(mouse_cursor_icon);   /* 图片数组在 mouse_cursor_icon.c 中 */

lv_obj_t * img = lv_img_create(panel);
lv_img_set_src(img, &mouse_cursor_icon);
lv_obj_center(img);

lv_img_set_zoom(img, 128);   /* 128 = 100%，256 = 200% */
lv_img_set_angle(img, 900);  /* 900 = 90 度（0.1 度单位） */
```

图片按钮：

```c
lv_obj_t * ib = lv_imgbtn_create(panel);
lv_imgbtn_set_src(ib, LV_IMGBTN_STATE_RELEASED, NULL, &img_released, NULL);
lv_imgbtn_set_src(ib, LV_IMGBTN_STATE_PRESSED,  NULL, &img_pressed,  NULL);
```

本工程没有启用文件系统驱动，所以 `lv_img_set_src(img, "S:/logo.png")` 不能用。图片要先用 LVGL 图片转换工具生成 C 数组，或者放在 `lvgl/examples/assets` 里那种格式。

### 6.4 Slider / Bar（滑块、进度条）

```c
lv_obj_t * slider = lv_slider_create(panel);
lv_obj_set_width(slider, 220);
lv_slider_set_range(slider, 0, 100);
lv_slider_set_value(slider, 30, LV_ANIM_OFF);
int32_t v = lv_slider_get_value(slider);

lv_obj_t * bar = lv_bar_create(panel);
lv_obj_set_size(bar, 220, 16);
lv_bar_set_range(bar, 0, 100);
lv_bar_set_value(bar, 30, LV_ANIM_OFF);
```

滑块事件：`LV_EVENT_VALUE_CHANGED`。进度条模式：

```c
lv_bar_set_mode(bar, LV_BAR_MODE_NORMAL);       /* 普通 */
lv_bar_set_mode(bar, LV_BAR_MODE_SYMMETRICAL);  /* 从中间向两边 */
lv_bar_set_mode(bar, LV_BAR_MODE_RANGE);        /* 范围显示 */
```

### 6.5 Switch / Checkbox（开关、复选框）

```c
lv_obj_t * sw = lv_switch_create(panel);
lv_obj_add_event_cb(sw, on_switch, LV_EVENT_VALUE_CHANGED, NULL);

bool on = lv_obj_has_state(sw, LV_STATE_CHECKED);

lv_obj_t * cb = lv_checkbox_create(panel);
lv_checkbox_set_text(cb, "Enable option");
lv_obj_add_event_cb(cb, on_check, LV_EVENT_VALUE_CHANGED, NULL);
```

### 6.6 Arc / LED / Spinner（弧形、LED、加载圈）

```c
lv_obj_t * arc = lv_arc_create(panel);
lv_obj_set_size(arc, 120, 120);
lv_arc_set_range(arc, 0, 100);
lv_arc_set_value(arc, 40);
lv_arc_set_angles(arc, 135, 45);   /* 起始/结束角度，0° 在右侧，顺时针 */
lv_obj_add_event_cb(arc, on_arc, LV_EVENT_VALUE_CHANGED, NULL);

lv_obj_t * led = lv_led_create(panel);
lv_led_set_color(led, lv_palette_main(LV_PALETTE_GREEN));
lv_led_set_brightness(led, 200);   /* 0~255 */
lv_led_on(led);
lv_led_off(led);
lv_led_toggle(led);

lv_obj_t * sp = lv_spinner_create(panel, 1000, 60);  /* 周期 ms，弧长 */
lv_obj_set_size(sp, 60, 60);
```

### 6.7 Dropdown / Roller（下拉框、滚轮选择）

```c
lv_obj_t * dd = lv_dropdown_create(panel);
lv_dropdown_set_options(dd, "One\nTwo\nThree");
lv_dropdown_set_selected(dd, 1);
lv_obj_add_event_cb(dd, on_dd, LV_EVENT_VALUE_CHANGED, NULL);

uint16_t idx = lv_dropdown_get_selected(dd);
char buf[32];
lv_dropdown_get_selected_str(dd, buf, sizeof(buf));

lv_obj_t * roller = lv_roller_create(panel);
lv_roller_set_options(roller, "A\nB\nC", LV_ROLLER_MODE_NORMAL);
lv_roller_set_visible_row_count(roller, 3);
uint16_t sel = lv_roller_get_selected(roller);
```

选项字符串用 `\n` 分隔。滚轮模式还有 `LV_ROLLER_MODE_INFINITE`。

### 6.8 Textarea / Keyboard（文本框、键盘）

```c
lv_obj_t * ta = lv_textarea_create(panel);
lv_obj_set_size(ta, 220, 44);
lv_textarea_set_one_line(ta, true);
lv_textarea_set_placeholder_text(ta, "input...");
lv_textarea_set_text(ta, "hello");
lv_textarea_add_text(ta, "!");

lv_obj_t * kb = lv_keyboard_create(lv_scr_act());
lv_obj_set_size(kb, LV_PCT(100), 240);
lv_obj_align(kb, LV_ALIGN_BOTTOM_MID, 0, 0);
lv_keyboard_set_textarea(kb, ta);
lv_obj_add_event_cb(kb, on_kb, LV_EVENT_READY, NULL);
lv_obj_add_event_cb(kb, on_kb, LV_EVENT_CANCEL, NULL);
```

键盘回调里隐藏键盘：

```c
static void on_kb(lv_event_t * e)
{
    lv_event_code_t code = lv_event_get_code(e);
    if(code == LV_EVENT_READY || code == LV_EVENT_CANCEL) {
        lv_obj_add_flag(lv_event_get_target(e), LV_OBJ_FLAG_HIDDEN);
    }
}
```

需要中文输入时不能只用这个英文键盘，要接入中文输入法或自定义键盘。

### 6.9 Table（表格）

```c
lv_obj_t * table = lv_table_create(panel);
lv_obj_set_size(table, 300, 180);
lv_table_set_col_cnt(table, 2);
lv_table_set_row_cnt(table, 3);

lv_table_set_cell_value(table, 0, 0, "Name");
lv_table_set_cell_value(table, 0, 1, "Value");
lv_table_set_cell_value(table, 1, 0, "Temp");
lv_table_set_cell_value(table, 1, 1, "25.6");
lv_table_set_col_width(table, 0, 140);

lv_obj_add_event_cb(table, on_table, LV_EVENT_VALUE_CHANGED, NULL);
```

选中单元格事件里用 `lv_table_get_selected_cell(table, &row, &col)` 读取位置。

### 6.10 Chart（图表）

```c
lv_obj_t * chart = lv_chart_create(panel);
lv_obj_set_size(chart, 300, 180);
lv_chart_set_type(chart, LV_CHART_TYPE_LINE);   /* LINE / BAR / SCATTER */
lv_chart_set_point_count(chart, 20);
lv_chart_set_range(chart, LV_CHART_AXIS_PRIMARY_Y, 0, 100);

static lv_chart_series_t * s_ser;   /* 回调里要用，所以放静态变量 */

s_ser = lv_chart_add_series(
    chart, lv_palette_main(LV_PALETTE_BLUE), LV_CHART_AXIS_PRIMARY_Y);

/* 定时追加数据 */
static void chart_timer_cb(lv_timer_t * t)
{
    lv_chart_set_next_value((lv_obj_t *)t->user_data, s_ser, rand() % 100);
}

lv_timer_create(chart_timer_cb, 1000, chart);   /* user_data 传入 chart */
```

曲线颜色、点数量、坐标范围都可以动态改。更新大量数据后可以 `lv_chart_refresh(chart)`。

### 6.11 List（列表）

```c
lv_obj_t * list = lv_list_create(panel);
lv_obj_set_size(list, 240, 280);

lv_list_add_text(list, "Menu");
lv_obj_t * b1 = lv_list_add_btn(list, LV_SYMBOL_WIFI, "WiFi");
lv_obj_t * b2 = lv_list_add_btn(list, LV_SYMBOL_SETTINGS, "Settings");
lv_obj_add_event_cb(b1, on_list_btn, LV_EVENT_CLICKED, NULL);
```

`LV_SYMBOL_*` 是内置符号（WiFi、设置、音量、播放等），依赖字体中的符号表。常用：`LV_SYMBOL_OK`、`LV_SYMBOL_CLOSE`、`LV_SYMBOL_HOME`、`LV_SYMBOL_WIFI`、`LV_SYMBOL_SETTINGS`、`LV_SYMBOL_PLAY`、`LV_SYMBOL_PAUSE`、`LV_SYMBOL_VOLUME_MAX`、`LV_SYMBOL_BATTERY_FULL`。

### 6.12 Tabview / Tileview（标签页、滑动分页）

```c
/* 标签页 */
lv_obj_t * tv = lv_tabview_create(lv_scr_act(), LV_DIR_TOP, 44);
lv_obj_t * tab1 = lv_tabview_add_tab(tv, "Home");
lv_obj_t * tab2 = lv_tabview_add_tab(tv, "Settings");

lv_obj_t * label = lv_label_create(tab1);
lv_label_set_text(label, "Home page");

/* 滑动分页 */
lv_obj_t * tile = lv_tileview_create(lv_scr_act());
lv_obj_t * t1 = lv_tileview_add_tile(tile, 0, 0, LV_DIR_RIGHT);
lv_obj_t * t2 = lv_tileview_add_tile(tile, 1, 0, LV_DIR_LEFT | LV_DIR_RIGHT);
```

Tileview 的最后一个参数是该格允许滑动的方向。

### 6.13 MsgBox（消息框）

```c
static const char * btns[] = {"OK", "Cancel", ""};

lv_obj_t * mbox = lv_msgbox_create(NULL, "Title", "Message text", btns, true);
lv_obj_center(mbox);
lv_obj_add_event_cb(mbox, on_msgbox, LV_EVENT_VALUE_CHANGED, NULL);

/* 在回调里读取按下的按钮 */
const char * txt = lv_msgbox_get_active_btn_text(mbox);
lv_msgbox_close(mbox);
```

`parent = NULL` 时消息框会自动放在顶层（带半透明背景），适合做模态对话框。

### 6.14 Calendar / Spinbox / Colorwheel / Meter（日历、数字框、色轮、仪表盘）

```c
/* 日历 */
lv_obj_t * cal = lv_calendar_create(panel);
lv_calendar_set_today_date(cal, 2026, 11, 10);
lv_calendar_set_showed_date(cal, 2026, 11);
lv_obj_add_event_cb(cal, on_cal, LV_EVENT_VALUE_CHANGED, NULL);
/* 回调里：
   lv_calendar_date_t date;
   if(lv_calendar_get_pressed_date(cal, &date) == LV_RES_OK) { ... } */

/* 数字框 */
lv_obj_t * sb = lv_spinbox_create(panel);
lv_spinbox_set_range(sb, 0, 9999);
lv_spinbox_set_digit_format(sb, 4, 2);   /* 4 位，小数点在第 2 位 */
lv_spinbox_set_step(sb, 1);
int32_t n = lv_spinbox_get_value(sb);

/* 色轮 */
lv_obj_t * cw = lv_colorwheel_create(panel, true);
lv_obj_set_size(cw, 120, 120);
lv_color_t color = lv_colorwheel_get_rgb(cw);

/* 仪表盘 */
lv_obj_t * meter = lv_meter_create(panel);
lv_obj_set_size(meter, 180, 180);
lv_meter_scale_t * scale = lv_meter_add_scale(meter);
lv_meter_set_scale_ticks(meter, scale, 41, 2, 8, lv_palette_main(LV_PALETTE_GREY));
lv_meter_set_scale_range(meter, scale, 0, 100, 270, 135);
lv_meter_indicator_t * needle =
    lv_meter_add_needle_line(meter, scale, 3, lv_palette_main(LV_PALETTE_RED), -10);
lv_meter_set_indicator_value(meter, needle, 60);
```

Meter 的坐标：`270` 是总角度，`135` 是起始角度；具体效果可以边调边看。

### 6.15 Canvas / Span / Win / AnimImg / Btnmatrix / Line（画布与其它）

```c
/* 画布：需要一块静态缓冲区，大小 = 宽 × 高 */
static lv_color_t cbuf[100 * 50];
lv_obj_t * canvas = lv_canvas_create(panel);
lv_canvas_set_buffer(canvas, cbuf, 100, 50, LV_IMG_CF_TRUE_COLOR);
lv_canvas_fill_bg(canvas, lv_color_white(), LV_OPA_COVER);

/* 富文本：不同片段不同样式 */
lv_obj_t * sp = lv_spangroup_create(panel);
lv_span_t * span1 = lv_spangroup_new_span(sp);
lv_span_set_text(span1, "Red ");
lv_style_set_text_color(&span1->style, lv_palette_main(LV_PALETTE_RED));
lv_span_t * span2 = lv_spangroup_new_span(sp);
lv_span_set_text(span2, "Blue");
lv_style_set_text_color(&span2->style, lv_palette_main(LV_PALETTE_BLUE));

/* 窗口：带标题栏和按钮 */
lv_obj_t * win = lv_win_create(lv_scr_act(), 44);
lv_win_add_title(win, "Window title");
lv_obj_t * close_btn = lv_win_add_btn(win, LV_SYMBOL_CLOSE, 44);

/* 帧动画：需要图片描述符数组，数组要 Static */
lv_img_dsc_t * frames[] = {&frame1, &frame2, &frame3};
lv_obj_t * anim = lv_animimg_create(panel);
lv_animimg_set_src(anim, frames, 3);
lv_animimg_set_duration(anim, 600);
lv_animimg_set_repeat_count(anim, LV_ANIM_REPEAT_INFINITE);
lv_animimg_start(anim);

/* 按钮矩阵 */
static const char * map[] = {"OK", "Cancel", ""};
lv_obj_t * bm = lv_btnmatrix_create(panel);
lv_btnmatrix_set_map(bm, map);

/* 线段 */
static lv_point_t pts[] = {{0, 0}, {100, 50}};
lv_obj_t * line = lv_line_create(panel);
lv_line_set_points(line, pts, 2);
```

更多控件（menu、keyboard、chart 的扩展功能）可以直接看 `lvgl/src/extra/widgets/*/` 下的头文件，每个函数都有注释。

---

## 7. 字体与图片

### 7.1 字体

默认字体是 Montserrat，只包含 ASCII 和部分符号，**没有中文字形**。所以当前界面用英文，避免显示成方块。

已启用：

```c
#define LV_FONT_MONTSERRAT_14 1   /* 默认字体 */
#define LV_FONT_MONTSERRAT_20 1   /* 标题用 */
```

用其他字号：

1. 在 `lv_conf.h` 把对应 `LV_FONT_MONTSERRAT_XX` 改成 1。
2. 在代码里：

```c
lv_obj_set_style_text_font(label, &lv_font_montserrat_28, 0);
```

### 7.2 显示中文

两种方式：

1. **启用内置 CJK 字体**（体积大、字形有限）：

   ```c
   #define LV_FONT_SIMSUN_16_CJK 1
   ```

   ```c
   lv_obj_set_style_text_font(label, &lv_font_simsun_16_cjk, 0);
   ```

2. **自己生成字库（推荐）**：用 LVGL 字体转换工具，只保留项目实际用到的汉字，选择 16/20 px，导出 C 文件放到 `ui/` 下，例如 `ui/font_my_16.c`，然后：

   ```c
   LV_FONT_DECLARE(font_my_16);
   lv_obj_set_style_text_font(label, &font_my_16, 0);
   ```

   `ui/*.c` 已经被 Makefile 自动收集，不需要改 Makefile。

注意：字体文件是二进制数组，会占 Flash/RAM；按需裁剪字符集。

### 7.3 图片

- 图片转换工具生成 `lv_img_dsc_t` 结构的 C 数组。
- 用 `LV_IMG_DECLARE(名称)` 声明，`lv_img_set_src(obj, &名称)` 使用。
- 本工程未启用 `LV_USE_FS_*`，不能直接读文件路径。
- 需要的图片资源放在 `ui/` 或单独目录，并确保 `.c` 被 Makefile 收集。

---

## 8. lv_conf.h 关键配置

本工程当前值：

| 宏 | 当前值 | 说明 |
| --- | --- | --- |
| `LV_COLOR_DEPTH` | 32 | 与 RK3568 framebuffer 的 32 bpp 对应 |
| `LV_COLOR_16_SWAP` | 0 | 16 位色时字节交换，本工程不用 |
| `LV_MEM_SIZE` | 2 MB | LVGL 内部堆，控件、样式、图片缓存都从这里分配 |
| `LV_MEM_CUSTOM` | 0 | 使用 LVGL 自带内存池 |
| `LV_TICK_CUSTOM` | 1 | 使用 `custom_tick_get()` 提供毫秒时钟 |
| `LV_DISP_DEF_REFR_PERIOD` | 30 ms | 默认刷新周期 |
| `LV_INDEV_DEF_READ_PERIOD` | 30 ms | 输入扫描周期 |
| `LV_USE_PERF_MONITOR` | 1 | 右下角显示 FPS/CPU |
| `LV_USE_LOG` | 0 | 日志关闭 |
| `LV_FONT_MONTSERRAT_14` | 1 | 默认字体 |
| `LV_FONT_MONTSERRAT_20` | 1 | 标题字体 |
| `LV_FONT_SIMSUN_16_CJK` | 0 | 内置 CJK 字体，默认关闭 |
| `LV_BUILD_EXAMPLES` | 0 | 示例代码不参与编译 |
| `LV_USE_DEMO_WIDGETS` | 0 | Widgets demo 不参与编译 |
| `LV_USE_FLEX` | 1 | Flex 布局 |
| `LV_USE_GRID` | 1 | Grid 布局 |

常用修改：

```c
/* 内存不够（创建大量对象/图片后出现分配失败） */
#define LV_MEM_SIZE (4 * 1024U * 1024U)

/* 关闭性能监视器 */
#define LV_USE_PERF_MONITOR 0

/* 打开日志（调试用） */
#define LV_USE_LOG 1
#define LV_LOG_LEVEL LV_LOG_LEVEL_WARN
#define LV_LOG_PRINTF 1

/* 打开示例（想直接调用 lv_example_* 时） */
#define LV_BUILD_EXAMPLES 1
```

修改 `lv_conf.h` 会导致全量重编，编译时间会变长，这是正常的。

### 内存监控

```c
lv_mem_monitor_t mon;
lv_mem_monitor(&mon);
printf("used: %u%%, frag: %u%%\n", mon.used_pct, mon.frag_pct);
```

频繁创建/删除对象容易产生碎片；长期运行的界面尽量复用对象，而不是反复创建销毁。

---

## 9. Makefile 与构建

关键部分：

```make
CROSS_COMPILE ?= aarch64-linux-gnu-
BIN := demo

CFLAGS ?= -O2 -g0
CFLAGS += -fno-strict-aliasing -Wall -Wextra -Wno-unused-parameter ...

CPPFLAGS += -I. -DLV_CONF_INCLUDE_SIMPLE -DLV_DRV_CONF_INCLUDE_SIMPLE
LDFLAGS ?= -static
LDLIBS += -lm

include $(LVGL_DIR)/lvgl/lvgl.mk
include $(LVGL_DIR)/lv_drivers/lv_drivers.mk

CSRCS += main.c mouse_cursor_icon.c $(wildcard ui/*.c)
CSRCS := $(sort $(patsubst ./%,%,$(CSRCS)))

# 配置里已禁用 demo/example，从构建列表里移除，避免每次全量编译
CSRCS := $(filter-out lvgl/demos/%,$(CSRCS))
CSRCS := $(filter-out lvgl/examples/%,$(CSRCS))
```

要点：

- **相对路径**：工程目录含空格，Makefile 用 `LVGL_DIR ?= .`，不要改回 `pwd` 绝对路径。
- **`CC` 选择**：Make 内置 `CC=cc`，所以用 `$(origin CC)` 判断，默认选 `aarch64-linux-gnu-gcc`。可以 `make CC=...` 覆盖。
- **静态链接**：板子 Buildroot libc 较旧，默认 `-static` 避免动态库版本不匹配。
- **`$(wildcard ui/*.c)`**：`ui/` 下新增 `.c` 自动参与编译。
- **`filter-out`**：`lvgl.mk` 会无条件收集 demos/examples 下所有 `.c`，即使 `lv_conf.h` 禁用也会编译成空文件。过滤掉可以显著缩短构建时间，也避免误以为在编译旧代码。
- **依赖追踪**：`-MMD -MP` 生成 `.d`，改头文件会触发相关文件重编。

常用命令：

```bash
make -j4          # 增量编译
make clean        # 删除 build/ 和 demo
make -j4          # 重新全量编译（clean 后单独执行）
file demo         # 应显示 ARM aarch64, statically linked
```

不要写成 `make clean && make -j` 这种在同一条并行命令里混用 clean 和目标的方式；分两步执行更稳妥。

### 新增源文件

- 放在 `ui/` 下：自动编译。
- 放在其他目录：在 Makefile 的 `CSRCS +=` 里显式添加，例如：

  ```make
  CSRCS += src/my_driver.c
  ```

### 改名

`BIN := demo` 可以改成其他名字，但部署脚本和本文命令要同步修改。当前保持 `demo`。

---

## 10. 上板运行与故障排查

### 10.1 部署

主机：

```bash
cd '/home/longguan/Desktop/Project mamenage/ALL_LEARN/Learn/嵌入式开发/LVGL/My_LVGL_Demo/lv_port_linux_frame_buffer'
make -j4
cp demo /srv/rk3568-share/lvgl-v8.2/demo
```

开发板：

```bash
cd /mnt/nfs/lvgl-v8.2
./demo
```

主机 IP `192.168.171.28`，板子 IP `192.168.171.29`，NFS 共享 `/srv/rk3568-share` 挂载到板上 `/mnt/nfs`。SSH 密码保存在主机私有配置中，不要写进项目文档。

### 10.2 运行前检查清单

```bash
# 1. 有没有旧程序占着屏幕
ps -C demo -o pid,ppid,etime,args

# 2. 板上看到的文件和主机是否一致
md5sum /mnt/nfs/lvgl-v8.2/demo

# 3. 有没有其他直接绘屏程序
ps -ef | grep -Ei "demo|fps|warehouse|run-gui" | grep -v grep

# 4. framebuffer 是否被占用
fuser /dev/fb0
```

如果 `ps` 里有多条 `./demo`，全部结束再启动新的：

```bash
pkill -TERM -x demo
sleep 2
ps -C demo -o pid,ppid,etime,args   # 应该为空；<defunct> 是无害的僵尸记录

cd /mnt/nfs/lvgl-v8.2
nohup setsid ./demo >/tmp/lvgl-demo.log 2>&1 </dev/null &
```

前台运行更方便看日志：

```bash
./demo
```

### 10.3 抓取屏幕验证（不用拍照）

板上：

```bash
dd if=/dev/fb0 of=/tmp/fb.raw bs=4096 count=600
```

RK3568 的 fb 是 1024×600、32 bpp、行跨度 4096 字节，所以 600 行正好 2,457,600 字节。

主机取回并转换（主机需要 Pillow）：

```bash
scp -O root@192.168.171.29:/tmp/fb.raw /tmp/fb.raw

python3 - <<'EOF'
from PIL import Image
raw = open('/tmp/fb.raw', 'rb').read()
img = Image.frombytes('RGBA', (1024, 600), raw, 'raw', 'BGRA')
img.convert('RGB').save('/tmp/fb.png')
EOF
```

打开 `/tmp/fb.png` 就能看到界面。注意 fb 的 32 bpp 在内存中是 BGRA 顺序；如果颜色不对，把 `BGRA` 换成 `RGBA` 试试。

本次验证截图：`开发板界面_最小框架_20261110.png`（见工程目录）。

### 10.4 常见问题

| 现象 | 常见原因 | 处理 |
| --- | --- | --- |
| 改了 UI，板子还是旧界面 | 旧 `./demo` 进程没退出，或多个 demo 同时运行 | `ps -C demo`；`pkill -TERM -x demo`；只启动一个 |
| 启动新程序后屏幕没变化 | 复制的不是本工程的二进制；或旧进程覆盖 | 对比主机和板上的 `md5sum`；`strings demo \| grep "Minimal Starter"` |
| 程序退出后画面保留 | fbdev 退出不会清屏，保留最后一帧 | 正常现象；重新运行会覆盖 |
| 黑屏/没有界面 | framebuffer 尺寸不匹配；`fbdev_init` 失败 | 看终端报错；核对 `/dev/fb0` 分辨率 |
| 触摸没反应 | `EVDEV_NAME` 不对；坐标轴/校准 | `evtest /dev/input/event6`；检查 `lv_drv_conf.h` |
| 中文显示成方块/空白 | 字体没有中文字形 | 启用 CJK 字体或生成自定义字库 |
| 编译报 `lv_font_montserrat_20` 未定义 | 字体没启用 | `lv_conf.h` 对应宏改 1 |
| 链接报 `lv_demo_widgets` 未定义 | demo 已禁用但代码仍在调用 | 删掉 demo 调用，或把 `LV_USE_DEMO_WIDGETS` 改 1 |
| 每次 make 都编译几百个文件 | `lvgl.mk` 收集了 demos/examples | 已有 `filter-out`；改 `lv_conf.h` 后全量重编是正常的 |
| 板子写不了 NFS 目录 | 服务端 `root_squash` | 日志写板上 `/tmp`；需要回传由主机预建文件 |
| 板子日志时间不对 | 板子没有 RTC，可能从 1970 年启动 | 不影响功能，不要用时间戳判断新旧 |
| 程序在板上打不开 fb | 另一个 GUI 正在运行 | 先退出其他程序（Warehouse、FPS 等） |

### 10.5 本次“一直显示旧页面”的完整原因

2026-11-10 遇到的现象：在 `My_LVGL_Demo/lv_port_linux_frame_buffer` 下重新编译并复制了 `demo`，板子仍然显示旧的 Widgets demo。

排查结果：

1. 主机上 `demo` 和 NFS 上的 `demo` MD5 一致，且包含 `LVGL 8.2 Minimal Starter` 字符串，说明编译和复制都是对的。
2. 板上执行 `ps -C demo -o pid,ppid,etime,args`，发现有 **10 个 `./demo` 进程**，最老的一个已经运行了 5 小时，是旧的 Widgets demo；后面几次启动的新程序也在跑。多个程序同时写 `/dev/fb0`，旧程序持续重绘，把新界面盖住了。
3. 结束所有 demo 进程后，只启动一次新程序，界面立即正常，抓帧验证通过。

根因：**不是 Makefile 编错，也不是复制错，而是旧进程没有退出**。另外 `lvgl.mk` 会无条件编译 demos/examples，看起来像“在编译以前的源码”，现在 Makefile 已经过滤掉。

---

## 11. 学习路线与练习

建议按顺序练，每个练习只改 `ui/app_ui.c`：

1. **Label + Button + 事件**：点击按钮改变标签文字（当前已实现计数）。
2. **Slider + Bar + user_data**：拖动滑块同步进度条（当前已实现）。
3. **Switch + Label**：开关打开时显示 `ON`，关闭显示 `OFF`。
4. **样式**：给按钮加按下颜色、圆角、边框；给标签换字体（`lv_font_montserrat_20`）。
5. **Flex 布局**：把控件排成两行三列；用 `lv_obj_set_flex_grow` 让某个控件占满剩余宽度。
6. **定时器**：做一个每秒更新的时钟/计数器标签。
7. **多页面**：两个屏幕，按钮来回切换，使用 `lv_scr_load_anim`。
8. **Textarea + Keyboard**：输入文字，按键盘确认后显示到标签。
9. **Chart**：用定时器每秒追加一个随机数，画折线图。
10. **Meter / Arc**：做一个仪表盘，滑块控制指针。
11. **图片与字体**：用 LVGL 图片/字体转换工具生成资源，显示 logo 和中文。
12. **性能**：打开 `LV_USE_PERF_MONITOR` 看 FPS，尝试减少重绘/对象数量。

官方参考代码：

- `lvgl/examples/widgets/`：每个控件的最小示例（当前未参与编译，但代码可以直接抄）。
- `lvgl/examples/layouts/`：flex、grid 示例。
- `lvgl/examples/others/`：定时器、动画、文件系统等。
- `lvgl/demos/widgets/`：完整 Widgets demo 源码（学习复杂布局和样式）。
- 8.2 文档：<https://docs.lvgl.io/8.2/>

查 API 的最快方式：

```bash
grep -n "lv_slider_" lvgl/src/widgets/lv_slider.h
grep -n "lv_chart_" lvgl/src/extra/widgets/chart/lv_chart.h
```

---

## 12. 常用 API 速查

### 12.1 命名规律

| 前缀/形式 | 含义 |
| --- | --- |
| `lv_<widget>_create(parent)` | 创建控件 |
| `lv_<widget>_set_xxx` | 设置属性 |
| `lv_<widget>_get_xxx` | 读取属性 |
| `lv_obj_*` | 所有对象通用 |
| `lv_event_*` | 事件相关 |
| `lv_style_*` | 共享样式 |
| `lv_anim_*` | 动画 |
| `lv_timer_*` | 定时器 |
| `lv_scr_*` | 屏幕 |
| `lv_disp_*` | 显示 |
| `lv_indev_*` | 输入设备 |
| `LV_EVENT_*` | 事件码 |
| `LV_STATE_*` | 状态 |
| `LV_PART_*` | 部件 |
| `LV_ALIGN_*` | 对齐 |
| `LV_FLEX_*` | Flex 枚举 |
| `LV_GRID_*` | Grid 枚举 |
| `LV_SYMBOL_*` | 内置符号字符串 |

### 12.2 通用对象 API

```c
lv_obj_t * obj = lv_obj_create(parent);
lv_obj_del(obj);
lv_obj_del_async(obj);
lv_obj_clean(obj);
lv_obj_set_pos(obj, x, y);
lv_obj_set_size(obj, w, h);
lv_obj_center(obj);
lv_obj_align(obj, align, x_ofs, y_ofs);
lv_obj_add_style(obj, &style, selector);
lv_obj_set_style_bg_color(obj, color, selector);
lv_obj_set_style_text_color(obj, color, selector);
lv_obj_set_style_text_font(obj, &font, selector);
lv_obj_set_style_radius(obj, radius, selector);
lv_obj_set_style_pad_all(obj, pad, selector);
lv_obj_set_style_border_width(obj, width, selector);
lv_obj_add_flag(obj, LV_OBJ_FLAG_HIDDEN);
lv_obj_clear_flag(obj, LV_OBJ_FLAG_HIDDEN);
lv_obj_add_state(obj, LV_STATE_CHECKED);
lv_obj_clear_state(obj, LV_STATE_CHECKED);
lv_obj_has_state(obj, LV_STATE_CHECKED);
```

常用标志位：

- `LV_OBJ_FLAG_HIDDEN`：隐藏。
- `LV_OBJ_FLAG_CLICKABLE`：可点击。
- `LV_OBJ_FLAG_SCROLLABLE`：可滚动。
- `LV_OBJ_FLAG_CHECKABLE`：可切换（开关/复选框）。
- `LV_OBJ_FLAG_EVENT_BUBBLE`：事件向父对象冒泡。
- `LV_OBJ_FLAG_OVERFLOW_VISIBLE`：允许子对象超出父对象显示。

### 12.3 颜色

```c
lv_color_hex(0x1B2430);
lv_color_make(27, 36, 48);
lv_palette_main(LV_PALETTE_BLUE);
lv_palette_darken(LV_PALETTE_BLUE, 2);
lv_palette_lighten(LV_PALETTE_BLUE, 2);
LV_COLOR_WHITE / LV_COLOR_BLACK
```

### 12.4 事件码

`LV_EVENT_PRESSED`、`PRESSING`、`PRESS_LOST`、`SHORT_CLICKED`、`LONG_PRESSED`、`LONG_PRESSED_REPEAT`、`CLICKED`、`RELEASED`、`SCROLL_BEGIN`、`SCROLL_END`、`SCROLL`、`GESTURE`、`KEY`、`FOCUSED`、`DEFOCUSED`、`LEAVE`、`HIT_TEST`、`COVER_CHECK`、`DRAW_MAIN_BEGIN`、`DRAW_MAIN`、`DRAW_MAIN_END`、`DRAW_POST_BEGIN`、`DRAW_POST`、`DRAW_POST_END`、`VALUE_CHANGED`、`INSERT`、`REFRESH`、`READY`、`CANCEL`。

### 12.5 屏幕切换动画

`LV_SCR_LOAD_ANIM_NONE`、`FADE_ON`、`FADE_OUT`、`OVER_LEFT`、`OVER_RIGHT`、`OVER_TOP`、`OVER_BOTTOM`、`MOVE_LEFT`、`MOVE_RIGHT`、`MOVE_TOP`、`MOVE_BOTTOM`、`OUT_LEFT`、`OUT_RIGHT`、`OUT_TOP`、`OUT_BOTTOM`。

### 12.6 布局枚举

- Flex 流：`LV_FLEX_FLOW_ROW`、`COLUMN`、`ROW_WRAP`、`COLUMN_WRAP`、`ROW_REVERSE`、`COLUMN_REVERSE`。
- Flex 对齐：`LV_FLEX_ALIGN_START`、`END`、`CENTER`、`SPACE_EVENLY`、`SPACE_AROUND`、`SPACE_BETWEEN`。
- Grid 对齐：`LV_GRID_ALIGN_START`、`CENTER`、`END`、`STRETCH`。
- Grid 描述：`LV_GRID_FR(n)`、`LV_GRID_CONTENT`、`LV_GRID_TEMPLATE_LAST`。

---

## 13. LVGL 8.2 与 9.x 的差异

本项目固定 8.2，以下是常见的 9.x 写法差异，看到时不要直接照抄：

| 8.2 | 9.x |
| --- | --- |
| `lv_img_create` / `lv_img_set_src` | `lv_image_create` / `lv_image_set_src` |
| `lv_btn_create` | `lv_button_create` |
| `lv_disp_drv_t` / `lv_disp_drv_register` | `lv_display_t` / `lv_display_create` |
| `lv_indev_drv_t` | `lv_indev_t` 新接口 |
| `lv_scr_act()` | `lv_screen_active()` |
| `lv_scr_load()` | `lv_screen_load()` |
| `lv_obj_del()` | `lv_obj_delete()` |
| `lv_obj_set_style_*` | 基本沿用 |
| `lv_conf.h` 的 `LV_COLOR_DEPTH` | `LV_COLOR_DEPTH`（9.x 配置项变化较大） |
| `lv_timer_handler()` | `lv_timer_handler()`（沿用） |

学习时优先看 8.2 文档和本工程 `lvgl/examples/`，不确定就看本地头文件。

---

## 附录 A：当前 app_ui.c 全文

截至 2026-11-10 的版本（供对照学习）：

```c
#include "app_ui.h"
#include "lvgl/lvgl.h"

/*Counter shared by the button callback and the label.*/
static uint32_t click_count;

static void on_click(lv_event_t * e)
{
    lv_obj_t * counter = lv_event_get_user_data(e);

    click_count++;
    lv_label_set_text_fmt(counter, "Clicked: %u", (unsigned)click_count);
}

/* 滑块值变化时，把值同步给进度条 */
static void on_slider_changed(lv_event_t * e)
{
    lv_obj_t * slider = lv_event_get_target(e);      /* 触发事件的对象 */
    lv_obj_t * bar    = lv_event_get_user_data(e);   /* 注册时传进来的参数 */

    lv_bar_set_value(bar, lv_slider_get_value(slider), LV_ANIM_OFF);
}

void app_ui_init(void)
{
    lv_obj_t * scr = lv_scr_act();
    lv_obj_set_style_bg_color(scr, lv_color_hex(0x0F1720), 0);

    /*A column container keeps the widgets stacked and centred.*/
    lv_obj_t * panel = lv_obj_create(scr);
    lv_obj_set_size(panel, 460, 320);
    lv_obj_center(panel);
    lv_obj_set_flex_flow(panel, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_flex_align(panel, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    lv_obj_set_style_pad_all(panel, 24, 0);
    lv_obj_set_style_pad_row(panel, 18, 0);
    lv_obj_set_style_bg_color(panel, lv_color_hex(0x1B2430), 0);
    lv_obj_set_style_border_width(panel, 0, 0);
    lv_obj_set_style_radius(panel, 12, 0);
    lv_obj_set_scrollbar_mode(panel, LV_SCROLLBAR_MODE_OFF);

    lv_obj_t * title = lv_label_create(panel);
    lv_label_set_text(title, "LVGL 8.2 Minimal Starter");
    lv_obj_set_style_text_font(title, &lv_font_montserrat_20, 0);
    lv_obj_set_style_text_color(title, lv_color_hex(0xF0F4F8), 0);

    lv_obj_t * hint = lv_label_create(panel);
    lv_label_set_text(hint, "Edit ui/app_ui.c to build your own UI");
    lv_obj_set_style_text_color(hint, lv_color_hex(0x8CA0B3), 0);

    lv_obj_t * counter = lv_label_create(panel);
    lv_label_set_text(counter, "Clicked: 0");
    lv_obj_set_style_text_color(counter, lv_color_hex(0xFF8800), 0);

    lv_obj_t * btn = lv_btn_create(panel);
    lv_obj_set_size(btn, 160, 48);
    lv_obj_add_event_cb(btn, on_click, LV_EVENT_CLICKED, counter);

    lv_obj_t * btn_label = lv_label_create(btn);
    lv_label_set_text(btn_label, "Click me ! !");
    lv_obj_center(btn_label);

    lv_obj_t * slider = lv_slider_create(panel);
    lv_obj_set_width(slider, 220);
    lv_slider_set_range(slider, 0, 100);
    lv_slider_set_value(slider, 30, LV_ANIM_OFF);

    lv_obj_t * bar = lv_bar_create(panel);
    lv_obj_set_size(bar, 220, 16);
    lv_bar_set_value(bar, 30, LV_ANIM_OFF);

    /* 注意顺序：bar 必须先创建好，才能作为 user_data 传进去 */
    lv_obj_add_event_cb(slider, on_slider_changed, LV_EVENT_VALUE_CHANGED, bar);
}
```

---

## 附录 B：本次改造与排障记录

| 时间（主机） | 操作 | 结果 |
| --- | --- | --- |
| 14:50 | 原工程构建 | 生成 1.96 MB 的 Widgets demo |
| 15:13 | 拆分 `main.c` 与 `ui/app_ui.c`，移除 `lv_demo_widgets()` | 新程序 1.33 MB，编译通过 |
| 15:27 | Makefile 改为 `$(wildcard ui/*.c)` | 新增 ui 文件自动编译 |
| 15:37 | 计数标签颜色改为橙色 `0xFF8800` | 编译通过 |
| 15:41 | Makefile 增加 `filter-out lvgl/demos`、`lvgl/examples` | 全量编译 183 个文件，0 个 demo/example |
| 15:42 | 复制新程序到 NFS | 板上仍显示旧界面 |
| 15:53 | `app_ui.c` 增加滑块 + 进度条联动 | 编译通过 |
| 15:54 | 重新编译并复制 | 板上仍显示旧界面 |
| 16:00 | 板端排查：`ps -C demo` 发现 10 个进程 | 最老进程为旧 Widgets demo，持续覆盖屏幕 |
| 16:01 | 结束全部 demo，只启动新程序 | 界面正常，抓帧确认 |

结论：

- 编译产物、NFS 文件、MD5 都正确。
- “还是旧页面”的根因是旧进程未退出，多进程同时写 framebuffer。
- Makefile 过滤 demos/examples 后，构建输出不再出现大量无关的 `CC lvgl/demos/...`。
- 最终验证截图：`开发板界面_最小框架_20261110.png`。

---

## 参考资料

- LVGL 8.2 官方文档：<https://docs.lvgl.io/8.2/>
- 本工程控件头文件：`lvgl/src/widgets/*.h`、`lvgl/src/extra/widgets/*/*.h`
- 本工程示例：`lvgl/examples/`
- 官方 Widgets demo：`lvgl/demos/widgets/`
- 字体转换工具：<https://lvgl.io/tools/fontconverter>
- 图片转换工具：<https://lvgl.io/tools/imageconverter>

---

*本文档基于 2026-11-10 的工程状态编写。修改代码后请同步更新附录 A 和排障记录。*
