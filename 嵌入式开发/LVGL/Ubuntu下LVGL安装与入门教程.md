# Ubuntu 下 LVGL 安装与入门教程

> 更新日期：2026 年 11 月 10 日。  
> 推荐组合：LVGL 9.6.0 稳定版 + SDL2 + CMake + C 语言。  
> 目标：在 Ubuntu 桌面运行一个可以点击计数的图形界面，并理解版本选择、工程结构和常见兼容性问题。  
> 验证范围：已核对官方文档与 v9.6.0 的配置、驱动和构建源码；当前机器检测为 Ubuntu 26.04.1 LTS，尚未安装 SDL2 开发包，也未在本机完成示例的完整编译和窗口交互验证。下文安装命令供你执行。

> **课堂源码说明（2026-11-10 补充）：老师提供的是 `release/v8.2` 配套源码，课堂工程应继续使用 8.2。本文的 9.6 配置和驱动初始化代码不能直接套用。已另建 [课堂源码 8.2 在 Ubuntu 与 RK3568 上的修改说明](</home/longguan/Desktop/Project mamenage/ALL_LEARN/Learn/嵌入式开发/LVGL/课堂工程_v8.2/课堂源码8.2在Ubuntu与RK3568上的修改说明.md>)，并下载三份官方 8.2 源码。请以该说明作为当前课程的使用入口。**

## 1. 应该下载什么版本

从零学习或新建项目，优先选择 **LVGL 9.6.0 稳定版**。

截至本文更新日期，官方最新稳定版为 9.6.0，发布于 2026 年 9 月 16 日。官方将其定位为 v9 系列最后一个版本，重点是稳定性和构建集成。以后阅读本文时，应重新查看发布页确认最新状态。[官方发布页](https://github.com/lvgl/lvgl/releases)、[9.6.0 更新说明](https://lvgl.io/docs/open/changelog/CHANGELOG)

| 使用情况 | 版本选择 |
| --- | --- |
| 从零学习、新建界面项目 | 优先使用 9.6.0，并固定该版本 |
| 完全跟随某套教程 | 使用教程指定的版本，尤其注意 8.x 与 9.x 的区别 |
| 接手已有项目 | 先保持现有版本，跑通以后再评估升级 |
| 使用开发板厂商 SDK | 以 SDK 明确支持的 LVGL 版本为准 |
| 使用界面生成工具或第三方控件 | 同时确认它支持的 LVGL 主版本和次版本 |

这里的“稳定版适合新项目”是版本选择建议，并不代表所有旧代码、旧驱动和生成工具都能直接兼容。

版本下载入口：[LVGL v9.6.0](https://github.com/lvgl/lvgl/releases/tag/v9.6.0)。本教程的源码路线会由 CMake 自动下载这个版本，无需再手动解压。

## 2. 先理解 LVGL 在 Ubuntu 中如何工作

LVGL 是一个图形界面库。你编写 C 代码来创建文本、按钮、图片和页面，再编译成可执行程序。

本教程各部分的分工如下：

| 部分 | 作用 |
| --- | --- |
| LVGL | 控件、样式、布局、事件、动画和界面绘制 |
| SDL2 | 创建 Ubuntu 桌面窗口，提供显示和鼠标等输入能力 |
| GCC / G++ | 编译应用和库代码 |
| CMake | 配置工程、组织源文件和链接依赖 |
| `lv_conf.h` | 选择 LVGL 功能、颜色格式和驱动等配置 |
| `main.c` | 初始化图形环境、创建界面、处理主循环 |

使用 SDL2 后，可以用鼠标模拟触摸屏操作，无需先接入 LCD 或开发板。官方的 PC 工程也提供 SDL 支持。[官方 SDL 驱动说明](https://lvgl.io/docs/open/integration/pc/sdl)

建议先完成第 3～5 节的源码路线。第 6 节的 PPA 路线是另一种选择，两种路线不需要全部执行。

## 3. 推荐路线：固定 9.6.0，从源码构建

这条路线把 LVGL 作为项目依赖下载到构建目录，便于固定版本和修改配置，也不依赖 PPA 是否已经为当前 Ubuntu 发行版发布二进制包。

### 3.1 安装开发工具和 SDL2

在 Ubuntu 桌面终端执行：

```bash
sudo apt update
sudo apt install build-essential cmake git pkg-config python3 python3-venv libsdl2-dev
```

检查安装结果：

```bash
gcc --version
g++ --version
cmake --version
git --version
pkg-config --modversion sdl2
```

本示例的顶层 CMake 配置要求 CMake 3.18 或更新版本。`libsdl2-dev` 是 SDL2 开发包；只安装运行库不足以编译应用。

LVGL 9.6 的 CMake 可以查找或下载部分外部依赖。本教程提前安装 SDL2，便于确认桌面开发依赖是否就绪。配置阶段仍需联网下载 LVGL，必要时也会准备 Python 工具环境。[官方 CMake 入门示例](https://lvgl.io/blog/announcement-lvgl-auto-dependency-management)

### 3.2 创建工程目录

```bash
mkdir -p "$HOME/lvgl_projects/ubuntu_lvgl_demo"
cd "$HOME/lvgl_projects/ubuntu_lvgl_demo"
```

在该目录创建以下三个文件。文件名的大小写需要一致：

```text
ubuntu_lvgl_demo/
├── CMakeLists.txt
├── lv_conf.h
└── main.c
```

后面的配置、编译和运行命令，都在 `ubuntu_lvgl_demo` 目录执行。

### 3.3 编写 lv_conf.h

把以下内容保存为 `lv_conf.h`：

```c
#ifndef LV_CONF_H
#define LV_CONF_H

/* 桌面示例使用 C 标准库分配内存。 */
#define LV_USE_STDLIB_MALLOC LV_STDLIB_CLIB

/* 本示例在同一线程中运行界面和 SDL。 */
#define LV_USE_OS LV_OS_NONE

/* 桌面显示采用 XRGB8888。 */
#define LV_COLOR_FORMAT_DEFAULT LV_COLOR_FORMAT_XRGB8888

/* 启用 SDL，明确选择软件显示后端。 */
#define LV_USE_SDL 1
#define LV_SDL_AUTO_BACKEND 0
#define LV_SDL_BACKEND LV_SDL_BACKEND_SW
#define LV_SDL_DIRECT_EXIT 1

/* 仅构建本教程的应用，暂不构建附带示例和演示。 */
#define LV_BUILD_EXAMPLES 0
#define LV_BUILD_DEMOS 0

/* 把日志输出到终端，便于排查问题。 */
#define LV_USE_LOG 1
#define LV_LOG_PRINTF 1

#endif
```

其余选项使用库的默认值。此配置面向 Ubuntu 桌面，不应直接作为所有单片机项目的配置；开发板的内存分配方式、颜色格式和驱动需要另外选择。

这些选项以 [v9.6.0 配置模板](https://github.com/lvgl/lvgl/blob/v9.6.0/lv_conf_template.h) 为准。复制官方完整模板时，需要按模板注释启用文件内容；本节给出的文件已经启用，可以直接保存。

### 3.4 编写 main.c

把以下内容保存为 `main.c`：

```c
#include <lvgl/lvgl.h>
#include <stdint.h>
#include <stdio.h>

static uint32_t click_count = 0;

/* 注册时只接收 LV_EVENT_CLICKED，因此每次点击更新一次。 */
static void count_button_clicked(lv_event_t *event)
{
    lv_obj_t *counter_label = lv_event_get_user_data(event);
    ++click_count;
    lv_label_set_text_fmt(counter_label, "Clicks: %lu",
                          (unsigned long)click_count);
}

int main(void)
{
    lv_init();

    lv_display_t *display = lv_sdl_window_create(800, 480);
    if (display == NULL) {
        fprintf(stderr, "Unable to create the SDL window.\n");
        return 1;
    }

    lv_sdl_window_set_title(display, "Ubuntu LVGL Demo");

    if (lv_sdl_mouse_create() == NULL) {
        fprintf(stderr, "Unable to create the mouse input device.\n");
        return 1;
    }

    lv_obj_t *screen = lv_screen_active();

    lv_obj_t *heading = lv_label_create(screen);
    lv_label_set_text(heading, "LVGL on Ubuntu");
    lv_obj_align(heading, LV_ALIGN_TOP_MID, 0, 40);

    lv_obj_t *counter = lv_label_create(screen);
    lv_label_set_text(counter, "Clicks: 0");
    lv_obj_align(counter, LV_ALIGN_CENTER, 0, -50);

    lv_obj_t *button = lv_button_create(screen);
    lv_obj_set_size(button, 180, 60);
    lv_obj_align(button, LV_ALIGN_CENTER, 0, 30);

    lv_obj_t *button_text = lv_label_create(button);
    lv_label_set_text(button_text, "Click me");
    lv_obj_center(button_text);

    /* 最后一个参数把计数标签传给事件回调。 */
    lv_obj_add_event_cb(button, count_button_clicked,
                        LV_EVENT_CLICKED, counter);

    for (;;) {
        lv_timer_handler();
        lv_sleep_ms(5);
    }
}
```

示例先使用英文，以便排除中文字库问题。显示中文需要字体包含相应字符，具体见第 8 节。

### 3.5 编写 CMakeLists.txt

把以下内容保存为 `CMakeLists.txt`：

```cmake
cmake_minimum_required(VERSION 3.18)
project(ubuntu_lvgl_demo LANGUAGES C CXX)

set(CMAKE_C_STANDARD 99)
set(CMAKE_C_STANDARD_REQUIRED ON)

# 明确告诉 LVGL 配置文件的位置。
set(LV_BUILD_CONF_PATH "${CMAKE_CURRENT_SOURCE_DIR}/lv_conf.h"
    CACHE PATH "LVGL configuration file" FORCE)

# 让 LVGL 在配置阶段读取 lv_conf.h 并处理所需依赖。
set(LV_BUILD_SET_CONFIG_OPTS ON CACHE BOOL "Read LVGL configuration" FORCE)

include(FetchContent)
FetchContent_Declare(
    lvgl
    GIT_REPOSITORY https://github.com/lvgl/lvgl.git
    GIT_TAG v9.6.0
    GIT_SHALLOW TRUE
)
FetchContent_MakeAvailable(lvgl)

add_executable(lvgl_demo main.c)
target_link_libraries(lvgl_demo PRIVATE lvgl::lvgl)
```

`GIT_TAG v9.6.0` 固定了依赖版本，避免再次配置时自动跟随开发分支。`LV_BUILD_CONF_PATH` 是此版本的 CMake 选项，生成编译定义时才使用 `LV_CONF_PATH`；不要把两者混为同一个 CMake 开关。[v9.6.0 构建实现](https://github.com/lvgl/lvgl/blob/v9.6.0/env_support/cmake/main.cmake)

此路线没有使用系统安装的 LVGL 包，因此不要求 `pkg-config --modversion lvgl` 能查到版本。

### 3.6 配置、编译和运行

依次执行；上一条成功后再执行下一条：

```bash
cmake -S . -B build -DCMAKE_BUILD_TYPE=Debug
cmake --build build -j2
./build/lvgl_demo
```

第一次配置需要下载 LVGL，所需时间取决于网络。这里使用两个编译任务，便于控制内存占用；机器资源充足时可以增加并行数量。

预期结果：

- 出现一个 800 × 480 的窗口，标题为 `Ubuntu LVGL Demo`。
- 界面显示 `LVGL on Ubuntu`、`Clicks: 0` 和一个按钮。
- 点击 `Click me`，计数依次增加。
- 点击窗口关闭按钮退出；也可以在启动它的终端按 `Ctrl+C`。

本配置启用了 `LV_SDL_DIRECT_EXIT`，最后一个窗口关闭时会退出程序。实际完成上面的编译和点击操作后，才算验证了当前机器的完整运行链路。

### 3.7 日常修改后如何重新运行

修改 `main.c` 后：

```bash
cmake --build build -j2
./build/lvgl_demo
```

修改 `lv_conf.h` 或 `CMakeLists.txt` 后，建议重新配置再编译：

```bash
cmake -S . -B build -DCMAKE_BUILD_TYPE=Debug
cmake --build build -j2
./build/lvgl_demo
```

如果切换了 LVGL 版本或构建配置，想排除旧缓存影响，可以使用一个新构建目录：

```bash
cmake -S . -B build-clean -DCMAKE_BUILD_TYPE=Debug
cmake --build build-clean -j2
./build-clean/lvgl_demo
```

保留 `main.c`、`lv_conf.h` 和 `CMakeLists.txt`。`build` 是生成目录，通常不需要纳入源码版本管理。

## 4. 示例代码为什么这样写

| 代码或概念 | 作用 |
| --- | --- |
| `lv_init()` | 初始化 LVGL，其他 LVGL 操作应在它之后进行 |
| `lv_sdl_window_create(800, 480)` | 创建窗口并接入 LVGL 显示驱动 |
| `lv_sdl_mouse_create()` | 把鼠标接入 LVGL 输入系统 |
| `lv_screen_active()` | 获取当前活动页面 |
| `lv_label_create(parent)` | 创建一个属于指定父对象的文本标签 |
| `lv_button_create(parent)` | 创建按钮 |
| `lv_obj_align(...)` | 设置对象相对于父对象的位置 |
| `lv_obj_add_event_cb(...)` | 注册事件回调，并传入用户数据 |
| `lv_timer_handler()` | 处理需要执行的 LVGL 定时任务，包括界面相关工作 |
| `lv_sleep_ms(5)` | 在循环中短暂休眠，避免没有间隔地占用 CPU |

按钮上的文字属于按钮，计数文字属于页面。父子关系会影响位置计算和对象生命周期；删除父对象也会删除其子对象。

`lv_timer_handler()` 需要持续被调用。界面创建完成后，如果程序立即结束，或主线程长期阻塞，窗口和交互都无法正常持续工作。

本例的 SDL 驱动会设置时间和延时回调，所以无需再额外手动增加 LVGL tick。移植到其他平台时，应按照该平台的集成方式接入时钟，不能照搬这一假设。[v9.6.0 SDL 驱动实现](https://github.com/lvgl/lvgl/blob/v9.6.0/src/drivers/sdl/lv_sdl_window.c)

## 5. 如何从示例继续学习

建议每次只增加一项功能，重新编译运行，观察结果：

1. 修改窗口大小、标题和标签文字，熟悉工程的构建过程。
2. 修改按钮的尺寸、位置、颜色和圆角，学习对象样式。
3. 添加第二个按钮，让它把计数清零，练习事件与用户数据。
4. 添加滑块和标签，拖动时显示数值，学习值变化事件。
5. 用 Flex 或 Grid 排列多个控件，减少手动计算坐标。
6. 添加图片和中文字体，学习资源转换与编译集成。
7. 创建多个页面，学习页面切换和对象生命周期。
8. 确定开发板，再接入真实显示、触摸、时钟和任务调度。

控件示例优先查看 [官方示例](https://lvgl.io/docs/open/examples)，并确认页面对应的版本。本文不要求先安装界面生成工具。

## 6. 可选路线：通过官方 PPA 安装

如果更希望直接使用预编译库，可以选择官方 PPA。这条路线使用系统库，和第 3 节通过 CMake 下载库的方式不同。

官方公布了 `liblvgl-sdl2-dev` 等包名，但本文未确认 PPA 是否已经为 Ubuntu 26.04 提供可安装的软件包。先检查支持情况和候选版本，再决定是否安装。[官方 PPA 安装说明](https://lvgl.io/blog/announcement-lvgl-ubuntu-ppa)

### 6.1 添加软件源并检查候选版本

```bash
sudo apt update
sudo apt install software-properties-common build-essential pkg-config
sudo add-apt-repository ppa:lvgl/lvgl
sudo apt update
apt-cache policy liblvgl-sdl2-dev
```

检查输出中的 `Candidate`，中文环境可能显示为“候选”：

- 有版本号：说明配置的软件源提供了候选包，再确认其上游版本是否符合项目要求。
- 显示 `(none)` 或找不到软件包：当前软件源没有可安装的候选包。
- 提示当前发行版没有 Release 文件：停止这条路线，删除刚添加的软件源，然后使用第 3 节。

删除刚添加的 LVGL PPA：

```bash
sudo add-apt-repository --remove ppa:lvgl/lvgl
sudo apt update
```

不要为了安装而把软件源的 Ubuntu 代号随意改成其他发行版的代号。

### 6.2 安装和确认版本

只有候选包可用、版本也符合需要时，再执行：

```bash
sudo apt install liblvgl-sdl2-dev
pkg-config --modversion lvgl
```

本教程示例针对 9.6.0。若安装出来是其他版本，应按该版本文档调整，或者回到固定 9.6.0 的源码路线。PPA 的后续升级可能改变系统库版本。

### 6.3 编译示例

可以使用第 3.4 节的 `main.c`，在它所在目录执行：

```bash
gcc -std=c99 main.c -o lvgl_demo $(pkg-config --cflags --static --libs lvgl)
./lvgl_demo
```

`pkg-config` 为编译器提供系统 LVGL 的头文件和链接参数；`--static` 同时取出静态链接需要的依赖参数。

这条路线不使用第 3.5 节的 CMake 配置，也不会通过项目里的 `lv_conf.h` 重新配置已经编译好的系统库。需要调整库级功能时，应使用可配置的源码构建。

## 7. 最新版的兼容性如何

需要分别考虑操作系统、应用代码、驱动和第三方工具。Ubuntu 上有官方集成路径，并不代表旧版本接口可以直接沿用。

| 兼容范围 | 使用建议 |
| --- | --- |
| Ubuntu 桌面开发 | 优先用 SDL2 验证窗口和鼠标交互；具体发行版、显示会话和依赖仍需实测 |
| LVGL 8.x 代码升级到 9.x | 按主版本迁移处理，重点检查显示与输入驱动、缓冲区和配置 |
| LVGL 9.5 升级到 9.6 | 检查配置项、头文件位置及编译警告，不能默认完全兼容 |
| 厂商 SDK 和显示驱动 | 以 SDK 或驱动维护者支持的版本为准 |
| 界面生成工具、第三方控件 | 核对导出代码适用版本及资源格式 |
| PC 模拟器与目标开发板 | 尽量固定同一个 LVGL 版本，分别维护平台配置 |

### 7.1 从 8.x 到 9.x，要特别注意什么

常见名称和接口变化包括：

| 较早版本中的写法 | 9.x 中对应的写法或处理方式 |
| --- | --- |
| `lv_btn_create(...)` | `lv_button_create(...)` |
| `lv_scr_act()` | `lv_screen_active()` |
| `lv_disp_drv_t` | 旧驱动结构已移除，使用新显示对象与接口 |
| `lv_disp_draw_buf_t` | 按新显示缓冲区接口迁移 |
| `lv_disp_draw_buf_init(...)` | 重新检查 `lv_display_set_buffers(...)` 的参数和单位 |

部分旧名称可能通过兼容映射继续可用，但这不足以让旧驱动整体兼容。尤其是 v9 显示缓冲区大小按**字节**指定，不能把旧代码的像素数量原样当成字节数传入。[官方 v9.0 迁移说明](https://lvgl.io/docs/open/9.0/CHANGELOG.html)

### 7.2 从 9.5 到 9.6，要特别注意什么

已有工程升级时，建议从 9.6 的配置模板重新应用自己的修改，并处理编译器指出的迁移项。公共头文件位置、默认颜色格式和部分驱动配置都有变化。

新代码优先使用公开接口，不要依赖 `src/` 下的内部结构。本文采用 `#include <lvgl/lvgl.h>`，并使用 `LV_COLOR_FORMAT_DEFAULT` 指定颜色格式。具体迁移以 [官方 9.5 → 9.6 迁移指南](https://lvgl.io/docs/open/changelog/migration-v9-6) 为准。

## 8. 常见问题与排查顺序

### 8.1 找不到 SDL.h 或 SDL2/SDL.h

检查是否安装了开发包：

```bash
pkg-config --modversion sdl2
pkg-config --cflags --libs sdl2
```

如果找不到：

```bash
sudo apt install libsdl2-dev
```

然后回到工程目录重新执行 CMake 配置和编译。

### 8.2 CMake 下载 LVGL 失败

先判断是否能访问 GitHub 和目标版本：

```bash
git ls-remote --tags https://github.com/lvgl/lvgl.git refs/tags/v9.6.0
```

如果命令超时或报网络错误，先解决网络或代理问题，再重试配置。如果 Git 下载正常，继续阅读 CMake 的具体报错，判断失败的是 LVGL 下载、Python 工具准备，还是其他依赖。

需要手动下载时，应选择同一个 `v9.6.0` 标签，并让工程从本地源码目录构建，避免临时换成其他版本来绕过网络问题。

### 8.3 Python 或 pcpp 相关错误

确认 Python 和虚拟环境支持已经安装：

```bash
python3 --version
sudo apt install python3 python3-venv
```

然后重新配置工程，观察第一条实际失败信息。若自动准备 Python 工具时访问包源失败，需要修复对应网络访问；安装 `python3-venv` 本身不能解决包源不可达。

### 8.4 编译报 lv_disp_drv_t 不存在

优先检查是否把 LVGL 8.x 的显示驱动放进了 9.x 工程。按照第 7 节迁移接口，或把整个工程恢复到驱动明确支持的版本。

不要只改一个结构体名称就假定迁移完成；初始化、刷新回调和缓冲区处理都需要一起核对。

### 8.5 能编译，但是没有窗口

在 Ubuntu 的图形桌面终端启动应用，查看终端错误和当前显示会话：

```bash
printenv XDG_SESSION_TYPE DISPLAY WAYLAND_DISPLAY
```

纯 SSH、无显示服务的服务器、容器或普通文本终端不一定具备创建桌面窗口的条件。先在本机桌面会话验证。这个 SDL 示例通常不需要用 `sudo` 运行。

### 8.6 窗口出现，但按钮不能点击

依次检查：

1. 是否调用 `lv_sdl_mouse_create()`，并确认没有创建失败。
2. 是否注册了 `LV_EVENT_CLICKED` 回调。
3. 主循环是否持续调用 `lv_timer_handler()`。
4. 是否有其他对象覆盖按钮，或按钮被设置为禁用。
5. 是否在回调或主线程中执行了长时间阻塞操作。

### 8.7 中文显示为方框或空白

需要为标签选择包含相应汉字的字体。仅把源码保存成 UTF-8，不能让字体自动增加汉字。

可以使用 [官方字体转换工具](https://lvgl.io/tools/fontconverter)，选择有使用授权的中文字体并导出需要的字符，将生成的 C 文件加入工程，再为标签设置字体。

嵌入式目标的字库大小会影响 Flash 和内存占用，入门时可以先只导出界面使用的字符。PC 上调试通过后，也应在开发板上确认字体资源和内存预算。

### 8.8 修改配置后行为没有变化

先确定自己使用哪条构建路线：

- 第 3 节源码路线：检查 `LV_BUILD_CONF_PATH` 是否指向当前 `lv_conf.h`，重新配置并编译。
- 第 6 节 PPA 路线：系统库已经编译好，修改应用目录的 `lv_conf.h` 不会重新编译系统库。

源码路线仍有疑问时，用第 3.7 节的新构建目录排除旧缓存影响。

## 9. 以后如何移植到开发板

电脑上的 SDL2 模拟器适合开发页面布局、样式和交互逻辑。目标平台还需要单独处理：

| 需要适配的部分 | 典型内容 |
| --- | --- |
| 显示输出 | LCD 驱动、刷新回调、DMA、显存与颜色格式 |
| 输入 | 触摸控制器、按键、编码器和坐标转换 |
| 时间与调度 | 时钟来源、定期处理 LVGL 任务、RTOS 集成 |
| 内存和资源 | 绘图缓冲区、字体、图片、堆与栈容量 |
| 平台配置 | `lv_conf.h`、驱动使能项和构建工具链 |

建议把界面创建代码逐渐独立为 `ui.c` / `ui.h`，将 SDL 初始化留在 PC 平台入口。这样移植时更容易保留界面代码，并替换平台适配部分。

模拟器的运行速度、内存余量和输入行为不能直接代表开发板。最终需要在真实硬件上检查刷新速度、内存占用、触摸与图片字体显示。

## 10. 官方资料

| 资料 | 用途 |
| --- | --- |
| [LVGL 发布页](https://github.com/lvgl/lvgl/releases) | 查询稳定版本与下载源码 |
| [v9.6.0 发布标签](https://github.com/lvgl/lvgl/releases/tag/v9.6.0) | 固定本文使用的版本 |
| [LVGL 官方文档](https://lvgl.io/docs/open) | 查询控件、样式、布局和 API |
| [SDL 驱动说明](https://lvgl.io/docs/open/integration/pc/sdl) | 配置 PC 窗口和输入 |
| [CMake 入门示例](https://lvgl.io/blog/announcement-lvgl-auto-dependency-management) | 理解源码依赖构建方式 |
| [Ubuntu 官方 PPA 说明](https://lvgl.io/blog/announcement-lvgl-ubuntu-ppa) | 查询预编译包使用方法 |
| [8.x → 9.x 迁移说明](https://lvgl.io/docs/open/9.0/CHANGELOG.html) | 迁移旧版驱动和接口 |
| [9.5 → 9.6 迁移说明](https://lvgl.io/docs/open/changelog/migration-v9-6) | 更新配置与头文件用法 |
| [官方 Linux 工程](https://github.com/lvgl/lv_port_linux) | 学习更多 Linux 显示后端 |
| [官方 VS Code 工程](https://github.com/lvgl/lv_port_pc_vscode) | 使用现成的 PC 调试工程 |

官方文档和工程默认分支会继续更新。复现本教程时，以 **v9.6.0** 的源码、配置和接口为准。
