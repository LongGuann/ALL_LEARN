# RK3568 Smart IM —— 嵌入式智能桌面终端与即时通信系统

> **项目定位**：基于 **RK3568 (ARM64 Embedded Linux)** 与 **LVGL 9.6** 打造的 1024×600 全栈 C 语言嵌入式智能桌面终端。集 **极简纸感 7 大功能页、6 色全局动态换肤、本地图片上传头像、实时气象看板、DeepSeek 多轮 AI 助手、TCP 并发群聊 + 局域网 UDP P2P 私聊、联网五子棋/2048/贪吃蛇、本地音视频播放、Linux 文件 IO 持久化与 RK3568 底层 sysfs/GPIO 联动** 于一体，并支持 **Native 原生 C / SquareLine Studio 双 UI 后端一键切换**。
>
> **核心技术栈**：C11 · RK3568 (Linux 4.19 / Buildroot 全静态部署) · LVGL 9.6 (`X11` / `fbdev` + `evdev`) · FreeType / `mmap + TinyTTF` 中文字库 · `lodepng` / `TJpgDec` 零依赖图像解码 · TCP / UDP / `epoll` / 原生 HTTP/1.1 / 自定义 RFC 1035 UDP DNS · Linux 文件 IO (`open/read/write/lseek/flock/sysfs`) · POSIX 多线程 (`pthread/mutex/cond`) · `fork/execvp/SIGSTOP/SIGCONT` 媒体进程管理 · cJSON · libcurl/OpenSSL · CMake · ASan/LSan。

---

## 一、 核心功能全景

| 模块 | 核心特性 | 工程实现亮点 | 状态 |
| :--- | :--- | :--- | :---: |
| **1. 登录与账号系统** | 注册、登录鉴权、ACK 应答、防重复登录 | 12B 定长二进制包头 + cJSON 负载；服务端在同一次 `flock(LOCK_EX)` 排他锁内原子查重并落盘至 `data/users.dat` | ✅ |
| **2. 首页 Dashboard** | 超大时钟、实时天气、CPU 温度、网络 IP、在线联系人、快捷入口 | 原生 TCP Socket 手拼 `HTTP/1.1 GET` 请求 Open-Meteo（支持 `chunked` 解码）；RK3568 静态环境内置 RFC 1035 UDP DNS 解析；每 5 秒采集 `/sys/class/thermal/thermal_zone0/temp` | ✅ |
| **3. 聊天与 AI 助手** | 微信式双栏布局：公共群聊、UDP P2P 私聊、DeepSeek 多轮 AI | 服务端非阻塞 `epoll` (LT) + `RingBuffer` 防粘包/半包 + 心跳超时踢出；私聊优先局域网 UDP 直连，不可达自动降级 TCP 中转；RK3568 无 `libcurl` 时由 Ubuntu 服务端异步代发 DeepSeek 请求；本地按会话落盘恢复最近 20 条记录 | ✅ |
| **4. 游戏中心** | 2048、贪吃蛇、五子棋（支持单机人机 AI + **真实 TCP 联网对战**） | 纯 LVGL 矢量图标（零缺字）；最高分/胜场落盘 `logs/game_scores.dat`；支持公共大厅/私聊窗口一键发起联网五子棋邀战与全局浮动应战横幅 | ✅ |
| **5. 本地音乐播放器** | 扫描 `assets/music/` 音频、播放/暂停/切歌/循环/进度条 | `fork + execvp` 拉起 `aplay / mpg123 / madplay / mplayer / gst-play-1.0`，`SIGSTOP/SIGCONT` 毫秒级暂停恢复，`waitpid(WNOHANG)` 零僵尸进程回收；首次启动自动合成示范 WAV | ✅ |
| **6. 本地视频播放器** | 扫描 `assets/video/` 视频、**全屏影院模式播放**、全屏选集与状态控制 | 仅全屏态播放（退出全屏自动停止）；对称 `60px 顶栏 + 1024×480 居中视口 + 60px 底控栏` 与 RK3568 `mplayer -vo fbdev2 -vf scale=1024:480 -aspect 1024:480` 像素级吻合，支持全屏选集抽屉与暂停/续播/切集 | ✅ |
| **7. 个人头像与本地上传** | 8 款内置 64×64 卡通位图头像 + **本地 JPG/PNG/BMP/RAW 上传导入** | 基于 LVGL 内置 `lodepng` + 流式 `TJpgDec`（64KB 恒定内存支持高像素照片）+ 自研 BMP 解析，自动居中方形裁剪与高质量缩放，持久化落盘并实时同步全员 | ✅ |
| **8. 全局动态主题与设置** | **6 色一键换肤**（曜石黑/科技蓝/樱花粉/赤焰红/翡翠绿/梦幻紫）+ 硬件开关 | 观察者回调机制 (`ui_theme_register_listener`) 实现 7 大页面零重启即时换肤并持久化至 `logs/theme.dat`；可实时开关 RK3568 GPIO120 LED / GPIO111 蜂鸣器提醒 | ✅ |
| **9. 双 UI 后端架构** | `-DUI_BACKEND=NATIVE` 与 `-DUI_BACKEND=SQUARELINE` 一键切换 | 通过 [app_ui.h](client/ui/app_ui.h) 统一接口解耦业务与界面，支持无缝接入 SquareLine Studio 导出工程（详见 [docs/SQUARELINE_GUIDE.md](docs/SQUARELINE_GUIDE.md)） | ✅ |

---

## 二、 目录结构说明

```text
01_RK3568综合项目/
├── CMakeLists.txt                # 顶层构建脚本（支持 PC / RK3568 与 NATIVE / SQUARELINE 组合）
├── cmake/
│   └── rk3568_toolchain.cmake    # ARM64 (aarch64-linux-gnu-gcc) 交叉编译工具链配置
├── common/                       # 客户端与服务端共享基础库
│   ├── protocol.h                # 12B packed 二进制帧头 + 全部 CMD 指令定义（含 AI 代理与五子棋联机）
│   ├── ring_buffer.c/.h          # 环形缓冲区，彻底解决 TCP 粘包/半包/脏字节重同步
│   └── log.c/.h                  # 统一分级彩色日志系统
├── server/                       # Ubuntu 并发服务端 (im_server)
│   ├── main.c                    # 非阻塞 epoll (LT) 主循环 + 30s 心跳超时清理 + 异步 AI 代理桥接
│   ├── db_file.c/.h              # Linux 文件 IO (open/read/write/lseek) + flock 读写锁用户库
│   ├── client_mgr.c/.h           # 在线客户端连接表管理
│   └── handler.c/.h              # 注册/登录/在线广播/群聊/私聊中转/改资料/AI 代理/五子棋转发
├── client/                       # 嵌入式图形客户端 (im_client)
│   ├── main.c                    # 业务事件分发器与主循环，完整解耦网络、硬件与 UI
│   ├── config.example.json       # 客户端配置模板（复制为 client/config.json 使用）
│   ├── hal/
│   │   ├── hal_display.c/.h      # 双平台显示与输入抽象（PC: X11 | RK3568: /dev/fb0 + /dev/input/event6）
│   │   └── hal_hw.c/.h           # RK3568 sysfs 温度采集 + GPIO120 LED / GPIO111 蜂鸣器异步提醒
│   ├── net/
│   │   ├── tcp_client.c/.h       # TCP 长连接线程、RingBuffer 拆帧、10s 心跳、3s 断线自动重连
│   │   ├── udp_peer.c/.h         # 局域网 UDP P2P 点对点私聊收发线程
│   │   └── http_service.c/.h     # 互斥锁+条件变量异步工作线程、原生 HTTP 天气、RFC1035 DNS、libcurl AI
│   ├── storage/
│   │   ├── font_loader.c/.h      # 双端字库引擎（PC: FreeType | RK3568: mmap+TinyTTF）+ 图标 Fallback
│   │   └── chat_store.c/.h       # 本地按会话文件 IO 聊天记录持久化（自动恢复最近 20 条）
│   ├── media/
│   │   └── media_player.c/.h     # 音视频子进程引擎（aplay/mplayer/gst-play-1.0）+ 自动生成示范 WAV
│   ├── ui/                       # NATIVE 原生 7 页高对比度 UI 后端
│   │   ├── app_ui.h              # 统一 UI 后端抽象契约
│   │   ├── ui_manager.c/.h       # 跨线程安全 UI 事件环形队列（30ms lv_timer 主线程消费）+ Toast
│   │   ├── ui_theme.c/.h         # 高对比分层色板 + 6 色全局动态换肤引擎
│   │   ├── avatar_assets.c/.h    # 8 款内置 64×64 位图头像 + PNG/JPG/BMP/RAW 本地图片上传裁剪引擎
│   │   ├── view_login.c/.h       # 登录 / 注册页
│   │   ├── view_main.c           # 顶栏 + 左侧导航 + 首页 Dashboard + 设置页 + 个人资料/图片上传弹窗
│   │   ├── view_chat.c/.h        # 双栏聊天页（群聊 / UDP 私聊 / AI 助手 / 50 条气泡防 OOM / 拼音输入法）
│   │   ├── view_games.c/.h       # 游戏中心（2048 / 贪吃蛇 / 单机+联网五子棋 + 全局应战横幅）
│   │   └── view_media.c/.h       # 本地音乐页 + 本地视频页（动态视口坐标精确同步）
│   └── ui_squareline/
│       └── app_ui_squareline.c   # SquareLine Studio 后端桥接层
├── assets/                       # 运行期资源目录
│   ├── fonts/zh_sans.ttf         # 汉仪文黑-85W 中文字库 (3.2 MB)
│   ├── avatars/                  # 本地自定义头像照片放置目录（支持直接放 .jpg/.png/.bmp 上传）
│   ├── music/                    # 本地音乐目录 (.wav / .mp3 / .ogg / .flac)
│   └── video/                    # 本地视频目录 (.mp4 / .avi / .mkv)
├── tests/                        # 单元测试与压测工具
│   ├── test_ring_buffer.c        # 环形缓冲 + 粘包/半包/脏字节重同步测试
│   ├── test_db_file.c            # 文件 IO + flock 原子查重/鉴权/原地更新测试
│   ├── test_http_service.c       # 异步任务队列 + 原生 HTTP 天气 + AI 接口测试
│   ├── test_udp_and_store.c      # UDP P2P + 本地聊天存储 + HAL 硬件联合测试
│   └── cli_client.c              # 命令行联调客户端
├── docs/
│   └── SQUARELINE_GUIDE.md       # SquareLine Studio 导入与二次开发指南
├── scripts/
│   └── deploy_rk3568.sh          # RK3568 一键交叉编译与推送脚本
└── third_party/
    ├── lv_conf.h                 # LVGL 9.6 裁剪配置（含 TinyTTF / FreeType / lodepng / TJpgDec）
    ├── lvgl/                     # LVGL 9.6 源码
    └── cjson/                    # cJSON 源码
```

---

## 三、 系统分层与跨线程并发架构

> **核心并发铁律**：LVGL 非线程安全。所有网络 IO（TCP、UDP、HTTP）与硬件异步提醒均在独立 POSIX 后台线程执行，解析后的纯数据结构统一封装为 `ui_event_t` 投递进带互斥锁的环形事件队列 `ui_post_event()`，由 LVGL 主线程 `lv_timer` 每 30ms 安全出队更新控件。

```mermaid
flowchart TB
    subgraph UI["LVGL 9.6 UI 主线程 (1024×600 · 6色动态换肤 · 图片头像 · 中文+图标Fallback)"]
        V1["登录/注册页 (view_login)"]
        V2["首页看板 & 设置 & 图片上传 (view_main)"]
        V3["双栏聊天 & AI 助手 (view_chat)"]
        V4["游戏中心: 2048/贪吃蛇/联网五子棋 (view_games)"]
        V5["本地音乐 & 精确视口视频播放 (view_media)"]
    end

    subgraph BRIDGE["线程安全调度桥梁"]
        Q1["UI 事件环形队列 (ui_manager + Mutex)"]
        Q2["HTTP 异步任务队列 (Mutex + pthread_cond_t)"]
    end

    subgraph WORKER["底层网络 · 存储 · 媒体 · 硬件抽象层"]
        T1["TCP 长连接线程 (tcp_client)<br/>RingBuffer 拆帧 · 10s 心跳 · 3s 自动重连"]
        T2["UDP P2P 线程 (udp_peer)<br/>局域网点对点私聊直连"]
        T3["HTTP 工作线程 (http_service)<br/>原生 HTTP 天气 · RFC1035 DNS · libcurl AI"]
        T4["媒体进程引擎 (media_player)<br/>fork/execvp · SIGSTOP/SIGCONT · waitpid"]
        T5["存储与硬件 (chat_store / avatar_assets / hal_hw)<br/>open+flock · lodepng/TJpgDec · sysfs/GPIO"]
    end

    UI -- "天气/AI 异步任务" --> Q2 --> T3
    UI -- "注册/登录/群聊/五子棋/AI代理" --> T1
    UI -- "局域网私聊直发" --> T2
    UI -- "音视频控制" --> T4
    UI -- "读写记录/导入头像/采温度" --> T5

    T1 -- "ui_post_event()" --> Q1
    T2 -- "ui_post_event()" --> Q1
    T3 -- "ui_post_event()" --> Q1
    Q1 -- "30ms lv_timer 主线程安全刷新" --> UI
```

---

## 四、 自定义应用层二进制 + JSON 混合协议

采用 **12 字节定长网络字节序包头 (`pkg_header_t`) + 变长 UTF-8 cJSON 负载**，通过 `__attribute__((packed))` 与 `_Static_assert(sizeof(pkg_header_t) == 12)` 保证 x86_64 服务端与 ARM64 开发板二进制 100% 对齐：

```text
 0                   1                   2                   3
 0 1 2 3 4 5 6 7 8 9 0 1 2 3 4 5 6 7 8 9 0 1 2 3 4 5 6 7 8 9 0 1
+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+
|                   magic = 0xAA55AA55 (htonl)                  |  4 Bytes
+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+
|       cmd (htons)             |       reserved = 0x0000       |  4 Bytes
+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+
|                  body_len (0 ~ 65536, htonl)                  |  4 Bytes
+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+
|                 UTF-8 cJSON Payload (body_len B)              |  N Bytes
+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+
```

主要指令码（详见 [common/protocol.h](common/protocol.h)）：
- `0x01 / 0x02`：`CMD_REGISTER_REQ / ACK`（原子注册）
- `0x03 / 0x04`：`CMD_LOGIN_REQ / ACK`（登录鉴权 + 返回 `user_info`）
- `0x05 / 0x06`：`CMD_ONLINE_LIST_REQ / RSP`（在线用户全员同步）
- `0x07`：`CMD_CHATROOM_MSG`（多人公共聊天室广播）
- `0x08`：`CMD_PRIVATE_MSG`（UDP 不可达时的 TCP 私聊降级中转）
- `0x09`：`CMD_UPDATE_PROFILE`（修改签名与头像 ID 并全员广播）
- `0x0A`：`CMD_HEARTBEAT`（10s 心跳保活，服务端 30s 超时清理）
- `0x0B / 0x0C`：`CMD_AI_CHAT_REQ / RSP`（RK3568 静态端经 Ubuntu 服务端代发 DeepSeek AI 请求）
- `0x0D`：`CMD_GAME_MSG`（联网五子棋 `invite / accept / move / restart` 信令）

---

## 五、 快速上手：PC 仿真与双端联调

### 1. 准备配置文件
```bash
cp client/config.example.json client/config.json
# 按需修改 server_ip、weather.city 与 ai.api_key（client/config.json 已被 .gitignore 忽略）
```

与开发板联调时，桌面端和板端都把 `server_ip` 指向运行 `im_server` 的 Ubuntu 主机局域网地址（这里是 `192.168.171.28`）。修改桌面配置后重新启动客户端并登录，在线联系人会更新该端的私聊地址。收到的私聊保存在对应联系人的会话内，工作台其他页面也会弹出新消息提示。

### 2. PC 端编译（Ubuntu + LVGL X11）
```bash
# 默认 NATIVE 原生 7 页 UI 后端
cmake -B build -DBUILD_TARGET=PC -DUI_BACKEND=NATIVE
cmake --build build -j$(nproc)

# 可选：切换 SquareLine Studio UI 后端编译
cmake -B build_sl -DBUILD_TARGET=PC -DUI_BACKEND=SQUARELINE
cmake --build build_sl -j$(nproc)
```

### 3. 开启「1 服务端 + 2 客户端」全链路联调
```bash
# 终端 1：启动 epoll 并发服务端（默认监听 0.0.0.0:8888，同时为 RK3568 提供 AI 代理）
./build/im_server

# 终端 2：客户端 A（UDP 9001）
./build/im_client 9001

# 终端 3：客户端 B（UDP 9002）
./build/im_client 9002
```

> **本地图片上传头像体验**：把任意 `.jpg / .png / .bmp` 照片放入 `assets/avatars/`（或工程根目录），登录后点击 **左侧边栏顶部头像** 或 **设置 → 个人资料 → 上传本地图片**，点选图片即可自动居中裁剪缩放为 64×64 圆形头像并持久化保存！

---

## 六、RK3568 真机编译、开机自启与 NFS 部署

针对 Buildroot 2018 裁剪系统（旧版 glibc、无板载编译器、无 `libcurl`、无 RTC 硬件时钟），工程内置 **零动态库依赖的全静态交叉编译方案**（`mmap + TinyTTF` 渲染中文 + `lodepng/TJpgDec` 解码本地图片 + RFC 1035 UDP DNS 获取天气 + Ubuntu 服务端代发 DeepSeek AI）：

### 1. 一键全静态交叉编译
```bash
cmake -B build_rk3568 \
      -DBUILD_TARGET=RK3568 \
      -DUI_BACKEND=NATIVE \
      -DCMAKE_TOOLCHAIN_FILE=cmake/rk3568_toolchain.cmake
cmake --build build_rk3568 --target im_client -j$(nproc)
```

### 2. 安装开机自启

在 Ubuntu 主机编译 RK3568 客户端后，从项目根目录执行：

```bash
./scripts/install_rk3568_autostart.sh 192.168.171.29 root \
  /srv/rk3568-share/rk3568_smart_im/client/config.json
```

末尾参数用于首次安装，提供已经配置好服务端地址的 `client/config.json`。安装脚本把客户端和资源安装到板载目录 `/root/rk3568_smart_im`，并启用 Buildroot 的 `/etc/init.d/S99smart-im` 开机入口。再次安装会保留板端配置、聊天记录和天气城市。

客户端开机先显示 Smart IM 动画，随后淡入登录页。默认 LVGL 界面的登录、注册、主工作台标签页和游戏子界面均有切换动效。显示启动画面和登录页只需要板载文件，登录、即时通讯和 AI 代理仍需 Ubuntu 上的 `im_server`。

在板端可查询状态、立即重启或查看启动日志：

```sh
/etc/init.d/S99smart-im status
/etc/init.d/S99smart-im restart
tail -n 40 /var/log/rk3568-smart-im.log
```

用 `/etc/init.d/S99smart-im stop` 停止本次运行。需要停用以后每次开机自启时，把启动文件改名为 `/etc/init.d/smart-im.disabled`，再用 `/etc/init.d/smart-im.disabled stop` 停止当前实例。

### 3. NFS 共享目录部署与真机运行

已启用板载客户端时，先在板端停止自启服务，再用 NFS 客户端调试。同一时间只运行一个占用触摸屏和 framebuffer 的客户端。
```bash
# Ubuntu 宿主机（假设 NFS 挂载目录为 /srv/rk3568-share <-> 开发板 /mnt/nfs）
cp -f build_rk3568/im_client /srv/rk3568-share/rk3568_smart_im/im_client
mkdir -p /srv/rk3568-share/rk3568_smart_im/assets/avatars
chmod 777 /srv/rk3568-share/rk3568_smart_im/logs /srv/rk3568-share/rk3568_smart_im/assets/avatars

# 确保 Ubuntu 端服务端运行中
./build/im_server
```

在 RK3568 开发板终端启动：
```bash
cd /mnt/nfs/rk3568_smart_im && ./run_rk3568.sh
```

> **板端硬件节点默认值**（可通过环境变量覆盖）：
> - 显示设备：`LVGL_FBDEV=/dev/fb0`（1024×600 32bpp XRGB8888）
> - 电容触摸：`LVGL_EVDEV=/dev/input/event6`（Goodix 触控）
> - 温度与告警：`/sys/class/thermal/thermal_zone0/temp` · LED `GPIO120` · 蜂鸣器 `GPIO111`

### 4. 切换天气城市

登录后，点首页天气卡右上角的「切换城市」，或进入「设置 → 天气城市 → 切换城市」。列表内置 40 个常用城市，选中后自动刷新实时温度、湿度和风速。客户端把选择保存到 `data/weather_location.json`，重启后继续使用。点击首页天气卡可重新请求当前城市的天气。

---

## 七、 单元测试与 ASan/LSan 零泄漏验收

```bash
# 运行全部核心模块单元测试
./build/test_ring_buffer
./build/test_db_file
./build/test_udp_and_store

# 开启 AddressSanitizer + LeakSanitizer + UBSan 内存查漏构建
cmake -B build_asan -DENABLE_ASAN=ON
cmake --build build_asan --target im_server test_ring_buffer test_db_file test_http_service test_udp_and_store -j$(nproc)
```

已验收通过项：
- **三端 0 警告编译**：PC `NATIVE`、PC `SQUARELINE`、`RK3568 aarch64 -static` 均零警告零错误通过 ✅
- **核心单元测试**：`test_ring_buffer`（7 字节极度碎片粘包/半包/脏字节重同步）、`test_db_file`（`flock` 原子注册/鉴权/原地修改）、`test_http_service`（异步队列 + 天气 + DeepSeek）、`test_udp_and_store`（UDP P2P + 历史落盘 + 硬件接口）全部通过 ✅
- **ASan/LSan 压测**：双端注册/登录 + 连续 100 条群聊粘包压测 + 资料同步 + 心跳保活 + `SIGINT` 优雅退出零泄漏 ✅
- **RK3568 真机实测**：1024×600 触控显示、中文与图标渲染、6 色动态换肤、本地图片上传头像、联网五子棋、本地音乐与精确视口视频播放、sysfs 温度与 GPIO120/111 联动全部实机跑通 ✅
