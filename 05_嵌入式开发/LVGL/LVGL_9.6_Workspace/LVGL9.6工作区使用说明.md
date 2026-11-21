# LVGL 9.6 工作与学习目录

创建日期：2026-11-12。基线版本：LVGL **9.6.0**。

工作区位置：

```text
/home/longguan/Desktop/Project mamenage/ALL_LEARN/Learn/嵌入式开发/LVGL/LVGL_9.6_Workspace
```

这是一个可以离线编译的 C 工程，包含桌面预览、无窗口渲染测试和 ARM64 Linux framebuffer 三种构建目标。原来的 `My_LVGL_Demo`、`课堂工程_v8.2` 独立保留。

## 1. 第一次使用

在终端执行：

```bash
cd '/home/longguan/Desktop/Project mamenage/ALL_LEARN/Learn/嵌入式开发/LVGL/LVGL_9.6_Workspace'
./启动桌面示例.sh
```

启动脚本会先增量编译，再打开 1024×600 的 X11 窗口。窗口中有可交互的按钮、滑块、开关和数据卡片，可以直接改源码练习。关闭窗口或按 `Ctrl+C` 退出。

也可以分开执行：

```bash
./scripts/build.sh desktop
./bin/desktop-starter/lvgl_demo
```

直接运行 `bin/` 下的程序不会自动重新编译；修改代码后使用启动脚本或先执行构建命令。

查看参数、改变窗口大小、定时退出：

```bash
./bin/desktop-starter/lvgl_demo --help
./bin/desktop-starter/lvgl_demo --width 800 --height 480
./bin/desktop-starter/lvgl_demo --duration-ms 2000
```

可以使用 VS Code 打开根目录中的 `LVGL9.6.code-workspace`。完成一次桌面编译后，C/C++ 扩展可以读取 `build/desktop-starter/compile_commands.json`。

## 2. 目录怎么用

```text
LVGL_9.6_Workspace/
├── app/
│   ├── main.c                      入口、参数、信号和 LVGL 主循环
│   ├── port/app_port.c              显示、输入和系统时间适配
│   ├── ui/app_ui.c                  自己编写的界面与业务事件
│   └── components/status_card.c     可复用的数据卡片组件
├── config/lv_conf.h                 LVGL 配置与字体开关
├── third_party/
│   ├── lvgl/                       LVGL 9.6.0 源码及原始许可证
│   └── lvgl-source.json             来源、版本和原始压缩包 SHA-256
├── ui/generated/                   SquareLine 导出的 C 文件、图片和字体
├── squareline/                     SquareLine .spj 工程及配套资源
├── assets/
│   ├── fonts/                      原始字体文件
│   ├── images/                     原始图片
│   └── icons/                      原始图标
├── exercises/                      后续学习练习，可按 01、02 等编号分目录
├── notes/                          学习笔记和问题记录
├── cmake/toolchains/                ARM64 工具链配置
├── scripts/                        编译、运行、自检脚本
├── build/                          CMake/Ninja 构建缓存，首次编译自动生成
├── bin/                            各目标的可执行文件
├── validation/                     渲染预览和验证记录
├── CMakeLists.txt
├── LVGL9.6.code-workspace
├── 启动桌面示例.sh
└── LVGL9.6工作区使用说明.md
```

日常修改 `app/`，在 `assets/` 保存原始素材，把设计源文件放入 `squareline/`。保持第三方源码独立，方便定位问题和以后升级。

## 3. 当前示例和无窗口自检

示例使用 Flex 布局，包含三个数据卡片和一个操作区域：

- `Count click`：点击后更新计数卡片。
- 滑块：更新目标值卡片。
- 开关：启用或禁用计数按钮。
- `Reset`：恢复计数、滑块值和按钮状态。

代码使用 LVGL 9.6 的 `lv_obj_set_scrollable`、`lv_obj_set_checked`、`lv_obj_set_disabled` 等接口，可作为新代码的参考。

无图形桌面时也可以编译、运行并检查交互逻辑：

```bash
./scripts/check.sh
```

该命令构建 headless 版本，执行 CTest，并生成 `validation/starter.ppm`。PPM 是实际软件渲染结果，可用常见图片查看器打开。

单独运行无窗口示例：

```bash
./scripts/build.sh headless
./bin/headless-starter/lvgl_demo --duration-ms 200 --screenshot validation/starter.ppm
```

`--self-test` 对内置学习界面的计数、滑块、开关和重置做联动测试。切换为自己的 SquareLine 界面后，需要针对新界面设计测试。

## 4. 接入 SquareLine Studio 1.6.3

Studio 1.6.3 支持 LVGL 9.6。建议先从一个空白的 9.6 工程开始，避免把旧版 8.x 资源直接混进来。

创建或设置工程时选择：

| 设置项 | 建议值 |
| --- | --- |
| LVGL 版本 | 9.6 / 9.6.0 |
| 导出语言 | C |
| 初始分辨率 | 1024×600，与桌面示例一致 |
| 颜色深度 | 32 bit，与默认 XRGB8888 配置一致 |
| 设计工程保存位置 | 本工作区的 `squareline/` 下 |
| UI Files Export Path | 本工作区的 `ui/generated/` |

使用 **Export UI Files** 导出界面即可。工作区已有入口、驱动和构建文件，完整硬件工程模板无需导出到工作区根目录。

默认 C 导出的 `ui.c` 和 `ui.h` 应直接位于 `ui/generated/` 中；`screens/`、`components/`、图片、字体等子目录会递归加入编译。若启用了自定义导出命名，需相应调整 `app/ui/app_ui.c` 中的 `ui_init()` 入口和 CMake 中的入口文件检查。

导出后执行：

```bash
./scripts/build.sh desktop squareline
./scripts/run.sh desktop squareline
```

恢复手写学习界面：

```bash
./scripts/run.sh desktop starter
```

两种界面使用不同的构建目录和可执行文件，不会混用缓存。CMake 会自动收集 `ui/generated/` 中的 C 源码；新增加的手写业务源文件则在根 `CMakeLists.txt` 的 `add_executable` 或 `target_sources` 中添加。

业务逻辑优先放在 `app/` 自己的文件中，再通过 Studio 事件回调或组件 hook 接入，方便重复导出。`ui/generated/` 作为生成区管理。

本基线启用了 Montserrat 14、16、20、28 字号。导出代码使用其他内置字号时，在 `config/lv_conf.h` 中启用对应字体；中文应在 Studio 中生成覆盖所需字符的字体。示例界面使用英文，源码、目录说明和学习记录可以使用中文。

PNG、SVG、Lottie、FreeType、ThorVG 等可选功能默认关闭，避免初始工程依赖外部库。初期可在 Studio 中将图片、字体导出为 C 数据。使用 SVG 或其他可选渲染功能时，需要一起补齐配置、依赖和相应 C/C++ 构建支持，不能只勾选导出选项。

## 5. ARM64 / RK3568 framebuffer 构建

当前电脑已安装 `aarch64-linux-gnu-gcc`，可执行：

```bash
./scripts/build.sh rk3568
```

产物：`bin/rk3568-starter/lvgl_demo`，为静态链接的 ARM64 Linux 程序，降低对目标板用户态 libc 版本的依赖。SquareLine 界面对应：

```bash
./scripts/build.sh rk3568 squareline
```

产物：`bin/rk3568-squareline/lvgl_demo`。使用 Studio 界面时，复制这个 `squareline` 产物到板子。

把相应程序复制到板子后，在板端执行：

```bash
chmod +x ./lvgl_demo
./lvgl_demo
```

RK3568 版本默认使用 `/dev/fb0` 显示，并自动启用此前已确认的 Goodix 触摸节点 `/dev/input/event6`；`starter` 和 `squareline` 两种界面共用这项配置。启动成功后终端会打印 `Touch input: /dev/input/event6`。

显示和触摸设备路径仍可通过环境变量覆盖。如果触摸节点编号变化，可通过 `cat /proc/bus/input/devices` 查找 Goodix 对应的 event 编号，再执行：

```bash
LVGL_FBDEV=/dev/fb0 LVGL_EVDEV=/dev/input/eventN ./lvgl_demo
```

把 `eventN` 替换成实际触摸节点。需要临时关闭触摸、仅验证显示时，显式设置空值：

```bash
LVGL_EVDEV= ./lvgl_demo
```

默认或指定的触摸节点无法打开时，程序会打印错误并退出，便于检查设备路径和访问权限。

运行账户需要具备目标 framebuffer 和输入设备的访问权限；按目标系统现有的设备权限配置执行。framebuffer 分辨率由驱动实际读取，命令行宽高参数用于桌面和 headless 版本。

这个版本使用 LVGL 9.6 内置的 framebuffer/evdev 驱动，不依赖旧版 `lv_drivers`。目标板若仅提供 DRM/KMS、Wayland 或专用显示接口，需要另加对应的 `app/port/` 适配。

交叉编译只证明源码和工具链可以生成 ARM64 程序，板端显示、触摸映射、性能和内核兼容性仍需实机验证。当前工作区准备过程不对现有开发板进行部署。

## 6. 学习顺序

1. **控件与事件**：修改 `app/ui/app_ui.c`，练习按钮、标签、滑块、开关以及事件回调。
2. **样式与布局**：调整字体、配色、圆角和间距，练习 Flex/Grid；分别用 1024×600、800×480 预览。
3. **组件复用**：扩展 `app/components/status_card.c`，加入数据更新接口，再做设置行、弹窗等组件。
4. **Studio 工作流**：创建一个 LVGL 9.6 设计，导出到 `ui/generated/`，在 `app/` 接入业务回调。
5. **定时器与数据**：使用 `lv_timer_create` 模拟传感器数据；保持 LVGL 操作在主循环线程中。
6. **ARM64 实机**：先验证 framebuffer 和输入，再处理中文字体、资源占用、刷新性能。
7. **第三方组件**：记录来源、许可证和适配版本，单独放入 `third_party/`，按需接入。

可以在 `exercises/01_button/` 等目录保存独立练习，在 `notes/` 记录“现象、原因、修改、验证结果”。这些目录已预留，不需要先为每一课建立完整工程。

## 7. 依赖与可重复构建

桌面编译需要 `gcc`、`cmake`、`ninja`、`pkg-config`、X11 开发库和 POSIX 线程支持。本机已具备这些依赖。移到其他 Ubuntu/Debian 电脑时，常用安装命令为：

```bash
sudo apt install build-essential cmake ninja-build pkg-config libx11-dev
```

ARM64 交叉构建另外需要：

```bash
sudo apt install gcc-aarch64-linux-gnu
```

脚本会自动处理目录名中的空格和中文。`BUILD_JOBS=4 ./scripts/build.sh desktop` 可以手动限制并行数；默认最多使用 8 个编译任务。

`build/` 是本机路径相关的缓存，移动工作区后重新构建即可。分发包不携带原准备目录的 CMake 缓存，但保留已验证的可执行文件。

## 8. 源码来源与版本管理

LVGL 源码取自本机已下载的 SquareLine Studio 1.6.3 内置 **LVGL 9.6.0** 源码包：

```text
/home/longguan/Downloads/SquareLine_Studio_Linux_v1_6_3/lvgl/lvgl_v9_6/lvgl_v9_6.zip
```

压缩包 SHA-256 和来源记录在 `third_party/lvgl-source.json`；原始许可证位于 `third_party/lvgl/LICENCE.txt`。这是 Studio 附带的源码发行包，不是上游完整 Git checkout，其中没有完整官方 demos/examples。当前 `app/` 中的界面是本工作区提供的学习示例。

上游资料：

- [LVGL v9.6.0 发布页](https://github.com/lvgl/lvgl/releases/tag/v9.6.0)
- [LVGL v9.6.0 官方源码](https://github.com/lvgl/lvgl/tree/v9.6.0)
- [LVGL v9.6.0 官方 demos](https://github.com/lvgl/lvgl/tree/v9.6.0/demos)
- [LVGL v9.6.0 官方 examples](https://github.com/lvgl/lvgl/tree/v9.6.0/examples)
- [Studio 更新记录](https://docs.squareline.io/docs/miscellanos/changelog/)
- [Studio 组件说明](https://docs.squareline.io/docs/components/)

当前项目通过编译期检查锁定 9.6.0。以后升级时同步检查 LVGL 源码、Studio 导出版本、`lv_conf.h`、驱动和自定义组件，不自动跟随开发分支。字体、图标和第三方组件各自保留原始许可证。

## 9. 验证与说明备份

准备过程的验证结果写入 `validation/验证结果.json`，渲染预览保存在 `validation/`。桌面窗口和无窗口渲染通过验证后，再以实际记录为准；ARM64 的显示与触摸需要开发板实测。

本说明的集中备份位置：

```text
/home/longguan/文档/项目说明合集/LVGL9.6工作区使用说明.md
```

以后修改本说明时同步更新该备份，保持两份最终版本一致。
