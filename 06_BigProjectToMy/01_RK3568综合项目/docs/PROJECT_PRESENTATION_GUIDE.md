# RK3568 Smart IM —— 按功能逐步讲解实战手册（结合最新源码）

> **使用方式**：本文档严格按照 **“打开程序 → 登录 → 首页 → 聊天 → AI → 游戏 → 音乐与歌词 → 视频 → 设置与换肤/头像 → 上板收尾”** 的真实使用顺序编排。
>
> 你在答辩、面试或现场演示时，**屏幕点到哪个功能，就按对应章节的 4 步结构往下讲**：
> 1. **口述话术**（自然口语，直接能照着说）
> 2. **运行链路**（点击之后底层一步步发生了什么）
> 3. **对应源码**（精确到文件和核心函数，随时能切 IDE 展示）
> 4. **技术深挖点**（一句话抛出最显功底的工程设计）

---

## 目录

- [开场白：30 秒先把全局讲清楚](#开场白30-秒先把全局讲清楚)
- [功能 1：开机启动页、双端显示适配与中文字库](#功能-1开机启动页双端显示适配与中文字库)
- [功能 2：账号注册、登录鉴权与中文拼音软键盘](#功能-2账号注册登录鉴权与中文拼音软键盘)
- [功能 3：首页信息看板（时钟、多城市天气、硬件温度与在线好友）](#功能-3首页信息看板时钟多城市天气硬件温度与在线好友)
- [功能 4：即时通讯（TCP 群聊、UDP P2P 私聊、历史记录与硬件提醒）](#功能-4即时通讯tcp-群聊udp-p2p-私聊历史记录与硬件提醒)
- [功能 5：DeepSeek 多轮 AI 助手（PC 直连 + RK3568 服务端代理）](#功能-5deepseek-多轮-ai-助手pc-直连--rk3568-服务端代理)
- [功能 6：游戏中心（2048、贪吃蛇与单机/联网五子棋）](#功能-6游戏中心2048贪吃蛇与单机联网五子棋)
- [功能 7：本地音乐播放器与沉浸式全屏同步歌词](#功能-7本地音乐播放器与沉浸式全屏同步歌词)
- [功能 8：本地全屏影院视频播放器（RK3568 视口协同）](#功能-8本地全屏影院视频播放器rk3568-视口协同)
- [功能 9：系统设置（6 色动态换肤、统一动效与本地照片上传头像）](#功能-9系统设置6-色动态换肤统一动效与本地照片上传头像)
- [功能 10：收尾总结（双 UI 后端解耦、测试验收与 RK3568 全静态部署）](#功能-10收尾总结双-ui-后端解耦测试验收与-rk3568-全静态部署)
- [附录：按功能速查的高频追问与高分答法](#附录按功能速查的高频追问与高分答法)

---

## 开场白：30 秒先把全局讲清楚

> **建议口述**：  
> “老师/面试官您好，我做的项目是 **基于 RK3568 和 LVGL 9.6 的智能桌面通信终端**，包含跑在 Ubuntu 上的并发服务端 `im_server`，以及既能在电脑上 X11 仿真、也能全静态交叉编译到 RK3568 开发板真机运行的图形客户端 `im_client`。  
> 在讲具体功能前，先交代一条贯穿整个客户端的核心架构原则：**LVGL 不是线程安全的**，所以我把界面刷新固定在主线程，把 TCP、UDP、HTTP、硬件提醒都放到后台独立线程，中间靠一个带互斥锁的环形事件队列做解耦，这样任何网络耗时或断网重连都不会卡死触摸屏。下面我按照用户的实际使用流程，逐个功能带您看界面表现和背后的代码实现。”

```mermaid
flowchart LR
    U["用户触控操作"] --> UI["LVGL UI 主线程<br/>app_ui.h 统一接口"]
    UI -- "回调派发任务" --> BG["后台工作线程<br/>TCP / UDP / HTTP / GPIO"]
    BG -- "ui_post_event() 写入加锁队列" --> Q["ui_manager 环形队列<br/>(Cap=32, Mutex)"]
    Q -- "30ms lv_timer 消费(单帧≤8条)" --> UI
```

---

## 功能 1：开机启动页、双端显示适配与中文字库

### ① 现场怎么讲
> “一启动客户端，首先会看到一个深色品牌启动页和循环滑动的加载条，而不是黑屏卡顿；后台趁这 1 秒多把中文字库、网络线程和 7 个界面全都初始化完，再平滑淡出切到登录页。另外这套代码通过硬件抽象层屏蔽了平台差异，电脑上走 X11 窗口，开发板上直接走 Framebuffer 显示和电容触摸输入。”

### ② 端到端运行链路
1. `client/main.c:416-478` 依次加载 `client/config.json` 与持久化城市位置 → 初始化硬件 GPIO → 探测本机局域网 IP → 初始化显示驱动 `hal_display_init()`。
2. 立刻调用 `boot_splash_show()` 在 `lv_layer_top()` 绘制全屏启动遮罩，并执行 `lv_refr_now(NULL)` 强制先刷出一帧画面，避免加载 3.2MB 中文字库时出现短暂黑屏。
3. 后台完成字库加载（`font_loader_init`）、UI 事件队列初始化（`ui_manager_init`）、拉起 HTTP/UDP/TCP 三条后台线程、构建全部 UI 视图。
4. 调用 `boot_splash_finish()` 计算已耗时，保证启动页最少平稳展示 1400ms 后执行 240ms 淡出动画并自动销毁自身。

### ③ 对应核心源码
- **启动编排**：`client/main.c`（`main()` 第 416~485 行）
- **开机启动页**：`client/ui/boot_splash.c`（`boot_splash_show()`、`boot_splash_finish()`）
- **双端显示与输入 HAL**：`client/hal/hal_display.c`
  - `hal_millis()`（第 28 行）：使用 `CLOCK_MONOTONIC` 单调时钟，防止系统时间跳变导致 LVGL 定时器卡死。
  - `hal_display_init()`（第 73 行）：`IM_TARGET_PC` 先用 `XOpenDisplay` 探测桌面再建 X11 窗口；`IM_TARGET_RK3568` 打开 `/dev/fb0`（`LVGL_FBDEV` 可覆盖）和 Goodix 触摸 `/dev/input/event6`（`LVGL_EVDEV` 可覆盖）。
- **双端中文字库**：`client/storage/font_loader.c`
  - PC 端用 `LV_USE_FREETYPE` 动态渲染 14/16/20/28/48px 五档字体。
  - RK3568 端用 `open + fstat + mmap(PROT_READ, MAP_PRIVATE)` 将 `assets/fonts/zh_sans.ttf` 零拷贝映射到虚拟内存，5 个字号共享同一份只读映射，交给 LVGL 内置 `TinyTTF` 解析。

### ④ 讲出深度的关键亮点
- **中文与图标零缺字技巧**：中文字库里没有 FontAwesome 图标（如 Wi-Fi、播放键），在 `font_loader.c:84-88, 127-131` 给每一档中文字体挂接了 `fallback = &lv_font_montserrat_XX`，LVGL 找不到字形时自动回退到内置图标字体。

---

## 功能 2：账号注册、登录鉴权与中文拼音软键盘

### ① 现场怎么讲
> “进入登录页后，顶部能实时看到服务端 TCP 连接状态。点任意输入框会自动从底部滑出封装好的**中文拼音软键盘**，支持中英文一键切换、汉字候选和空格上屏。点击注册或登录后，客户端把账号密码以及本机 IP 和 UDP 端口打包发给 Ubuntu 服务端；服务端校验完返回标准 ACK，如果密码错或账号已经在别的设备登录就会拦下来；一旦服务端重启或断网，客户端也不会卡死，后台每 3 秒自动重连。”

### ② 端到端运行链路
```mermaid
sequenceDiagram
    participant U as 登录页 (view_login)
    participant M as client/main.c
    participant T as tcp_client 线程
    participant S as server/main.c + handler.c
    participant D as server/db_file.c
    participant Q as ui_manager 队列

    U->>M: 点击登录 -> on_login(acc, pwd)
    M->>T: tcp_client_send_login(acc, pwd, local_ip, udp_port)
    T->>S: 12B 大端包头 (0xAA55AA55, CMD_LOGIN_REQ) + cJSON
    S->>S: epoll_wait -> RingBuffer 拆包 -> handler_dispatch
    S->>D: db_user_verify() 持 LOCK_SH 共享锁查验密码
    S->>S: client_mgr_find_by_account() 防重复顶号
    S-->>T: CMD_LOGIN_ACK {ack:1, user_info} + 广播在线列表
    T->>Q: ui_post_event(UI_EVT_LOGIN_ACK)
    Q->>M: 30ms lv_timer 消费 -> on_ui_event()
    M->>U: app_ui_show_shell() 进入主界面
```

### ③ 对应核心源码
- **登录表单与中文拼音软键盘**：
  - `client/ui/view_login.c`（`on_submit_clicked`、`on_toggle_mode`、`on_toggle_eye`、`view_login_set_conn_state`）
  - `client/ui/ui_pinyin_kb.c/.h`：基于 `lv_ime_pinyin` + 精简高频简体中文词库，做成 42px 候选栏 + 210px 键盘复合控件，显隐自动清空未上屏拼音，且适配 6 色换肤。
- **自定义应用层协议**：`common/protocol.h`
  - 12 字节 packed 包头：`magic(0xAA55AA55) + cmd + reserved + body_len`（`_Static_assert` 保证 ARM64 与 x86_64 字节布局严格一致，大端编解码，限制单帧负载 ≤ 64KB）。
- **防 TCP 粘包/半包核心**：`common/ring_buffer.c` + `server/main.c:133-164` + `client/net/tcp_client.c:354-375`
  - 显式维护 `size` 消除空满歧义，跨尾边界自动两段 `memcpy`。
  - 拆包状态机：先 `rb_peek(12)` 预读包头 → 魔数不对或长度越界就 `rb_consume(1)` 单字节滑动重同步 → 剩余字节不够 `12 + body_len` 就 `break` 等半包补齐 → 凑齐整帧再消费分发。
- **服务端并发与心跳保活**：`server/main.c` + `server/client_mgr.c`
  - 非阻塞 `epoll` (LT 模式)，1 秒超时巡检；`check_heartbeat_timeout()` 采用**两阶段清理**（先收集超过 30 秒无数据的 `fd`，再统一关闭并广播下线），避免边遍历连接池边改槽位。
  - 客户端 `tcp_client.c` 每 10 秒发 `CMD_HEARTBEAT`，写操作由 `g_send_mtx` 互斥锁串行保护；停止时 `shutdown(SHUT_RDWR)` 立即唤醒阻塞中的 `select/recv`。
- **文件 IO 持久化用户库**：`server/db_file.c`
  - 定长 164 字节结构体 `db_user_record_t` 落盘到 `data/users.dat`。
  - **注册防并发竞态（`db_user_register`, 第 113 行）**：在**同一次 `flock(LOCK_EX)` 排他锁临界区内**完成全表扫描查重 + `lseek(SEEK_END)` 追加写入，彻底消除 TOCTOU 并发重名漏洞。

### ④ 讲出深度的关键亮点
- **为什么采用“二进制包头 + JSON 负载”混合协议？** 定长二进制头负责高效定界和防粘包，JSON 负责业务字段灵活扩展（后期加头像、签名、五子棋坐标都不用改包头）。
- **连接池优雅防崩**：服务端和客户端都屏蔽了 `SIGPIPE` 并使用 `MSG_NOSIGNAL`，防止对端异常断网写 Socket 导致整个进程崩溃。

---

## 功能 3：首页信息看板（时钟、多城市天气、硬件温度与在线好友）

### ① 现场怎么讲
> “登录成功后进入首页看板：左侧是大号实时时钟，右侧展示实时天气卡片、RK3568 的 CPU 温度、本机 IP 和 UDP 端口，下方是在线联系人列表和各功能快捷入口。天气支持点击弹窗自由切换城市并自动记住；哪怕把网络拔掉，点刷新天气也完全不会卡死界面。”

### ② 端到端运行链路
1. **时钟刷新**：`view_main.c` 创建 1 秒 `lv_timer`（`clock_and_media_timer_cb`），用线程安全的 `localtime_r()` 同步刷新顶栏、首页与登录页时间。
2. **多城市天气异步拉取**：
   - 点击城市弹窗选新城市 → `weather_location_save()` 持久化保存 → 递增全局请求代数 `g_weather_generation` → 调用 `http_service_request_weather_at_async()` 将任务压入带条件变量的环形队列。
   - 后台 `http_worker_thread()` 唤醒出队（**出队后立刻解锁**，绝不持锁做网络 IO）→ 走原生 TCP Socket 发 `HTTP/1.1 GET` 访问 Open-Meteo → 解码 `chunked` 并用 `cJSON` 提取温度、湿度、风速、WMO 天气码 → 通过 `ui_post_event()` 回到主线程。
   - 主线程 `client/main.c:386-390` 比对 `ev->weather_generation == g_weather_generation`，匹配才更新卡片。
3. **硬件温度采集**：`client/main.c:88-93` 5 秒定时器调用 `hal_hw_read_soc_temp()` 轮询 `/sys/class/thermal/thermal_zone0~5/temp`（毫摄氏度转浮点）。
4. **在线联系人同步**：任意用户登录、下线或改头像签名，服务端 `handler_broadcast_online_list()` 单次预序列化 JSON 后广播全员，客户端刷新首页头像排和聊天页好友列表。

### ③ 对应核心源码
- **首页与天气城市选择弹窗**：`client/ui/view_main.c`（`clock_and_media_timer_cb`、`build_weather_picker`、`on_weather_city_pick`）
- **异步 HTTP 引擎与手写 DNS**：`client/net/http_service.c`
  - 生产者-消费者队列：`enqueue_task()` + `http_worker_thread()`（第 862~922 行，`while` 循环防 `pthread_cond_wait` 虚假唤醒）。
  - 手写 HTTP/1.1 与分块解码：`http_raw_get()`（第 484 行）+ `decode_chunked_body()`（第 177 行）。
  - **RK3568 静态编译专属手写 DNS**：`resolve_ipv4_via_udp_dns()`（第 383~473 行）。
- **温度采集**：`client/hal/hal_hw.c`（`hal_hw_read_soc_temp`, 第 78 行）。

### ④ 讲出深度的关键亮点
- **为什么 RK3568 端要手写 RFC 1035 UDP DNS？** 开发板 Buildroot 系统 glibc 较老，客户端采用 `-static` 全静态编译；但 glibc 的 `getaddrinfo()` 运行期会动态加载 `libnss_dns.so`，静态构建下容易失效。因此我在 `IM_TARGET_RK3568` 宏下自己按 RFC 1035 协议构造 UDP 53 端口 DNS 查询包（主备 `223.5.5.5` / `114.114.114.114`），并处理了响应压缩指针（`0xC0`），彻底做到零动态库依赖。
- **防旧回包覆盖新城市**：连续快速切换两个城市时，靠 `g_weather_generation` 代数校验自动丢弃迟到的旧请求结果，且未执行的排队天气任务会被最新位置替换。

---

## 功能 4：即时通讯（TCP 群聊、UDP P2P 私聊、历史记录与硬件提醒）

### ① 现场怎么讲
> “切到聊天页，采用微信式双栏布局：左边置顶 AI 助手和公共聊天室，下面是实时在线好友；右边是聊天气泡和输入栏。群聊走服务端 TCP 广播；点具体好友私聊时，因为登录时双方交换了局域网 IP 和 UDP 端口，所以**优先走局域网 UDP 点对点直发**，减轻服务端转发压力，万一跨网段发不通会自动降级走 TCP 服务端转发。每次切换会话都会从本地磁盘自动恢复最近 20 条记录；如果我在别的页面收到新消息，顶部会弹 Toast 提示，同时开发板上的 LED 会闪烁、蜂鸣器会短鸣一声。”

### ② 端到端运行链路
- **发消息路径（`client/main.c:handle_send_message`）**：
  1. 先本地上屏气泡（`app_ui_chat_append_message`）并写入本地会话文件（`chat_store_append`）。
  2. 群聊 → `tcp_client_send_chatroom_msg()` → 服务端 `handle_chatroom_msg()` 预序列化后广播给除自己外所有在线成员。
  3. 私聊 → 先调 `udp_peer_send_msg(peer->ip, peer->udp_port, ...)` → 返回失败则打日志降级调 `tcp_client_send_private_msg()` 经服务端 `handle_private_msg()` 定向转发。
- **收消息路径（`client/main.c:368-384`）**：
  1. `tcp_client` 或 `udp_peer` 线程收到后统一归一化为 `UI_EVT_CHAT_MSG` 投递队列。
  2. 主线程落盘 `chat_store_append()` → 调用 `hal_hw_notify_new_message()` 触发硬件提醒 → 若正好停留在当前频道就追加气泡，否则（或未停留在聊天页）弹出顶部 Toast。

### ③ 对应核心源码
- **双栏聊天与防 OOM 气泡淘汰**：`client/ui/view_chat.c`
  - `enforce_bubble_limit()`（第 331~341 行）：单会话最多保留 `CHAT_MAX_BUBBLES`（50 条）LVGL 控件，超限自动 `lv_obj_delete()` 销毁最早气泡（数据已在磁盘里），防止长时间聊天内存膨胀。
- **UDP P2P 模块**：`client/net/udp_peer.c`
  - `udp_peer_get_local_ip()`（第 52 行）：对临时 UDP Socket 调用 `connect(server_ip)` 触发内核路由选路，再用 `getsockname()` 精准拿到出口网卡 IP，不写死网卡名。
  - `udp_peer_start()`（第 204 行）：端口顺延探测 20 个端口方便多开联调；设置 1 秒 `SO_RCVTIMEO` 使 `recvfrom()` 定期醒来检查退出标志，实现优雅 `pthread_join()`。
- **本地历史持久化**：`client/storage/chat_store.c`
  - 按 `logs/chat_<账号>_<频道>.dat` 分会话存储，写加 `LOCK_EX`、读加 `LOCK_SH`。
  - **`chat_store_load_recent()`（第 86 行）**：先 `lseek(SEEK_END)` 算出总条数，再直接 `lseek` 跳到倒数第 20 条位置顺序读出，即使几万条记录也是 $O(1)$ 定位。
- **板载 GPIO 异步提醒**：`client/hal/hal_hw.c`
  - `hal_hw_notify_new_message()`（第 145 行）：创建分离线程（`pthread_detach`）跑 `led_blink_thread()`，操作 `/sys/class/gpio/gpio120`（LED 双闪）和 `gpio111`（蜂鸣器短鸣 80ms），绝不阻塞 UI 主线程。

### ④ 讲出深度的关键亮点
- **协议选型有理有据**：强可靠/中心分发走 TCP，局域网低延迟点对点走 UDP 并带 TCP 兜底，接收端统一抽象为同一种 UI 事件，界面层完全无感。

---

## 功能 5：DeepSeek 多轮 AI 助手（PC 直连 + RK3568 服务端代理）

### ① 现场怎么讲
> “我把 DeepSeek AI 助手做成了聊天列表里的置顶联系人，完全复用这套中文字库和聊天气泡。提问后界面先显示一个旋转的‘AI 思考中’提示，完全不卡屏；而且支持连续多轮上下文对话，点右上角可以一键清空记忆。最关键的是，RK3568 精简版系统里没有 `libcurl` 和根证书，所以我设计了一套**服务端异步代理模式**：PC 端直接调 DeepSeek，开发板端则把问题通过 TCP 发给 Ubuntu 服务端，由服务端后台线程代发 HTTPS 请求再把结果推回开发板。”

### ② 端到端运行链路
- **PC 端（`#ifdef IM_USE_LIBCURL`）**：UI 提问 → `http_service_ask_ai_async()` 入队 → 后台线程拼装 `[system, 最近5轮历史..., user]` JSON → `curl_post_json()` 带 Bearer Token 访问 DeepSeek → 解析 `choices[0].message.content` → 更新滑动窗口 → `UI_EVT_AI_REPLY` 刷新气泡。
- **RK3568 端（无 `libcurl`）**：UI 提问 → `tcp_client_send_ai_req(text, false)` 发送 `CMD_AI_CHAT_REQ` → `server/handler.c:handle_ai_chat_req()` 把任务丢进**服务端自己的 `http_service` 后台线程**并立刻返回 `epoll` 循环 → DeepSeek 返回后在 `on_server_ai_reply()` 回调中回发 `CMD_AI_CHAT_RSP` → 开发板收到后取消加载动画并显示回答。

### ③ 对应核心源码
- **客户端双模分支**：`client/main.c:213-220, 238-247`
- **多轮历史滑动窗口与 libcurl 封装**：`client/net/http_service.c`
  - `g_ai_history[10]`（5 轮问答，第 323~368 行）：互斥锁保护，满 10 条时 `memmove` 淘汰最早一条。
  - `curl_write_cb()`（第 229 行）：响应动态扩容并设 256KB 上限防异常大包 OOM；支持 `IM_CA_BUNDLE` 环境变量指定 CA 证书。
- **服务端异步代理**：`CMakeLists.txt:87`（服务端直接复用同一份 `http_service.c`）+ `server/handler.c:383-414`。

### ④ 讲出深度的关键亮点
- **零阻塞代理架构**：服务端 `epoll` 主线程收到板端 AI 请求只是往后台队列里塞一个任务，耗时几秒钟的 HTTPS 请求全在服务端工作线程跑，完全不会拖慢其他客户端的群聊和心跳。

---

## 功能 6：游戏中心（2048、贪吃蛇与单机/联网五子棋）

### ① 现场怎么讲
> “游戏中心里内置了 2048、贪吃蛇和五子棋，最高分和胜场会自动存盘。其中五子棋既可以跟内置的评分 AI 单机下棋，也可以在群聊或者好友私聊里点右上角一键发起**真实 TCP 联网对战**；对手不管当时正在看首页还是听歌，屏幕顶部都会弹出全局应战横幅，点一下就能直接切进棋盘实时同步落子。”

### ② 端到端运行链路
1. **单机游戏**：2048 按触控方向合并方块并刷新 `logs/game_scores.dat`；贪吃蛇由 220ms `lv_timer` 驱动，切换离开游戏页时调用 `view_games_on_leave()` 自动暂停定时器，防止后台继续撞墙。
2. **联网五子棋信令闭环**：
   - 发起方点「发起五子棋」→ 执黑先手，发送 `CMD_GAME_MSG {action:"invite", to:"chatroom"或好友账号}`。
   - 服务端 `server/handler.c:handle_game_msg()` 根据 `to` 字段自动决定全员广播还是定向单播。
   - 接收方收到 `UI_EVT_GAME_MSG` → 触发硬件提醒 + 在 `lv_layer_top()` 显示全局悬浮邀战横幅。
   - 接收方点「接受」→ 回发 `action:"accept"`（执白后手）→ 双方进入棋盘，之后每落一子发 `action:"move", x, y, stone`，支持胜负判定与 `action:"restart"` 同步重开。

### ③ 对应核心源码
- **游戏界面、AI 与联机状态机**：`client/ui/view_games.c`
  - 战绩持久化：`load_scores()` / `save_scores()`（第 61~86 行）。
  - 联机邀战与信令分发：`view_games_start_online_invite()`（第 1235 行）、`view_games_on_net_event()`（第 1258 行）。
  - 离页自动暂停：`view_games_on_leave()`（第 1306 行）。
- **服务端五子棋信令路由**：`server/handler.c:444-486`（`handle_game_msg`）。

### ④ 讲出深度的关键亮点
- **协议复用与全局交互**：只加了 1 个指令码 `CMD_GAME_MSG (0x0D)` 就支撑起了完整的双人实时联机对局；通过把邀战横幅挂在 `lv_layer_top()`，实现了类似手机通知栏的跨页面响应体验。

---

## 功能 7：本地音乐播放器与沉浸式全屏同步歌词

### ① 现场怎么讲
> “音乐页会自动扫描 `assets/music/` 目录下的音频，即使目录为空，程序首次启动也会自动用代码合成两首示范 WAV 曲目保证开箱就能听。支持播放、暂停、切歌、列表循环、随机播放和 ALSA 系统音量调节。点击封面还能展开一个 **Apple Music 风格的全屏沉浸式歌词页**：左侧是专辑封面和控制区，右侧会实时解析同名 `.lrc` 歌词文件，跟着播放进度毫秒级逐句高亮放大、平滑滚动。”

### ② 端到端运行链路
1. **播放子进程控制**：点击播放 → `media_music_play()` 先停掉旧进程 → 按扩展名与系统环境自动选择 `aplay / mpg123 / madplay / mplayer / gst-play-1.0` → `fork() + execvp()` 拉起子进程播放。
2. **暂停与进度计时**：点暂停给子进程发 `SIGSTOP` 冻结，点继续发 `SIGCONT` 恢复；用单调时钟记录起始时间和累计暂停时长，提供毫秒级精确进度 `media_music_get_elapsed_ms()`。
3. **LRC 歌词解析与同步**：切歌时 `view_lyrics_load_track()` 自动查找同名 `.lrc` → `lrc_parser.c` 用 **POSIX C 正则表达式**解析出歌名、歌手、偏移量与全部时间戳行并排序 → `view_lyrics.c` 的 120ms 定时器不断拿当前毫秒进度做**二分查找**，驱动右侧歌词高亮和平滑居中滚动。

### ③ 对应核心源码
- **音频子进程引擎与示范曲合成**：`client/media/media_player.c`
  - 示范 WAV 合成：`generate_demo_wav()`（第 73 行，手拼 44 字节 RIFF/WAVE 头 + 谐波正弦波 + 淡入淡出包络防爆音）。
  - 进程拉起与防僵尸：`spawn_cmd()`（重定向 stdio 到 `/dev/null`，`execvp` 失败调 **`_exit(127)`** 防冲刷父进程缓冲）、`poll_proc()`（`waitpid(WNOHANG)`）、`stop_proc()`（挂起态先 `SIGCONT` 再 `SIGTERM`，超时补 `SIGKILL`）。
  - 毫秒计时与音量：`media_music_get_elapsed_ms()`、`media_set_volume()`（调用 `amixer` 控制 ALSA 混音器）。
- **POSIX 正则 LRC 歌词解析器**：`client/media/lrc_parser.c/.h`
  - 使用 `<regex.h>`（`REG_EXTENDED`），兼容 UTF-8 BOM、单行多时间戳、百分秒/毫秒精度、`[offset:...]` 偏移及逐字标签清洗；`lrc_find_active_index()` 二分查找定位当前句。
- **全屏歌词页与普通音乐页**：`client/ui/view_lyrics.c` + `client/ui/view_media.c`。

### ④ 讲出深度的关键亮点
- **教科书级 Linux 进程控制**：`fork/execvp/_exit` + `SIGSTOP/SIGCONT` + `waitpid(WNOHANG)` 全部落地到真实业务里，既有毫秒级暂停响应，又彻底杜绝了僵尸进程和子进程异常退出拖垮主程序的问题。
- **纯 C 正则 + 二分同步**：不依赖任何第三方歌词库，纯用 POSIX `<regex.h>` 解析复杂 LRC 格式，配合单调时钟毫秒计时和二分查找，实现了流畅的沉浸式歌词体验。

---

## 功能 8：本地全屏影院视频播放器（RK3568 视口协同）

### ① 现场怎么讲
> “视频页会自动扫描 `assets/video/` 下的视频文件，点选后进入 1024×600 全屏影院模式播放，支持暂停、续播、上一集/下一集，点右侧还能滑出选集抽屉。这里在 RK3568 真机上解决了一个很典型的底层冲突：开发板上的 MPlayer 用 `fbdev2` 输出时会直接往 `/dev/fb0` 屏幕正中央画画面，很容易把 LVGL 按钮盖住或者花屏，所以我做了**几何、时序和生命周期三层协同**。”

### ② 端到端运行链路
1. 点击视频 → 如果全屏歌词浮层开着先无动画隐藏，同时 `media_video_play()` 自动先停掉背景音乐避免 ALSA 音频设备争用。
2. `view_media.c:start_fullscreen_video()` 显示挂在 `lv_layer_top()` 的全屏影院界面（**60px 顶栏 + 1024×480 中央黑底视口 + 60px 底控栏**），先执行 `lv_refr_now(NULL)` 强制把顶底控制栏刷进 `/dev/fb0`。
3. 拉起视频子进程：RK3568 端执行 `mplayer -vo fbdev2 -vf scale=1024:480 -aspect 1024:480`（宽高偶数像素对齐），让画面严丝合缝落在中央 `y=60..540` 区域，绝不碰上下控制栏。
4. 展开右侧选集抽屉时自动发 `SIGSTOP` 暂停视频，防止视频帧覆盖抽屉文字；收起抽屉自动 `SIGCONT` 续播；点退出全屏立刻 `media_video_stop()` 杀进程并调用 `lv_obj_invalidate(lv_screen_active())` 恢复桌面 UI。

### ③ 对应核心源码
- **全屏影院 UI 与抽屉联动**：`client/ui/view_media.c`（`start_fullscreen_video` 第 521 行、`exit_video_fullscreen` 第 560 行）
- **平台差异化视频后端**：`client/media/media_player.c`（`media_video_play` 第 403~460 行，RK3568 走 `mplayer fbdev2`，PC 端走 `gst-play-1.0 / mplayer`）。

### ④ 讲出深度的关键亮点
- **双进程共享 `/dev/fb0` 不花屏的三层隔离**：几何隔离（对称 60px 顶底栏 ↔ 1024×480 居中缩放）、时序隔离（`lv_refr_now` 先绘栏 + 抽屉弹出自动 `SIGSTOP`）、生命周期隔离（退出全屏立刻回收子进程并整屏重绘）。

---

## 功能 9：系统设置（6 色动态换肤、统一动效与本地照片上传头像）

### ① 现场怎么讲
> “最后看设置页和整体交互细节：第一，内置 6 套主题色，点一下所有 7 个页面和软键盘实时换肤、无需重启，并且自动持久化；第二，整个系统切页、弹窗、抽屉、键盘和 Toast 都接了统一动画引擎，丝滑且随时可打断；第三，可以开关板载 LED/蜂鸣器提醒，修改签名和头像，而且支持**直接导入本地 JPG/PNG/BMP 照片**，自动居中裁剪缩放到 64×64 圆形头像并同步给所有在线好友。”

### ② 端到端运行链路
1. **全局 6 色动态换肤（观察者模式）**：各页面初始化时调 `ui_theme_register_listener()` 注册换肤回调；用户切色时 `ui_theme_set_id()` 写入 `logs/theme.dat` 并遍历回调列表，全界面零重启同步变色。
2. **本地图片裁剪上传头像**：
   - 点「上传本地图片」→ `avatar_assets_scan_dir()` 扫描本地目录列出图片文件（也支持手动输入路径）。
   - 点选图片 → `avatar_assets_import_file()` 按文件头魔数自动分流解码（PNG 走 LVGL 内置 `lodepng`、JPEG 走流式 `TJpgDec`、BMP 走自研 24/32 位解析器）→ 自动居中方形裁剪缩放到 64×64 BGRA8888 → 持久化为 `.raw` 文件并原地覆盖缓冲区 + `lv_obj_invalidate()` 全屏刷新。
   - 点击保存资料 → 发送 `CMD_PROFILE_UPDATE` → 服务端 `db_file.c:db_user_update_profile()` 通过 `lseek(fd, -(off_t)sizeof(rec), SEEK_CUR)` 回退一条记录长度**原地覆写**磁盘，并全员广播最新在线列表。

### ③ 对应核心源码
- **6 色换肤引擎**：`client/ui/ui_theme.c`（`ui_theme_init`、`ui_theme_register_listener`、`ui_theme_set_id`）
- **全局过渡动画引擎**：`client/ui/ui_anim.c/.h`（基于 `translate_x/y + opa` 样式变换，不破坏 Flex 布局且切页时 `ui_anim_cancel` 安全打断）
- **零依赖头像光栅化与本地图片解码**：`client/ui/avatar_assets.c`
  - 内置 8 款卡通头像：纯 C 软件光栅化（渐变、1px 抗锯齿圆、三角形、微笑弧）。
  - **高清 JPEG 恒定内存流式缩放**：`decode_jpeg_to_bgra64()` + `jpg_out_cb()`（第 450~528 行）。
- **资料原地落盘**：`server/db_file.c:186-220`（`db_user_update_profile`）。

### ④ 讲出深度的关键亮点
- **68KB 内存解码几千万像素照片**：在 `TJpgDec` 的 MCU 块回调里直接做居中方形区域判断，并累加到 64×64 像素桶求均值（Box Filter 下采样），无需在内存里解压整张几十兆的原图，非常适合内存受限的嵌入式开发板。

---

## 功能 10：收尾总结（双 UI 后端解耦、测试验收与 RK3568 全静态部署）

### ① 收尾话术（20 秒漂亮收口）
> “在工程架构和质量保障上，我最后补充三点：  
> 第一，业务层和界面层通过 `app_ui.h` 做了彻底解耦，CMake 支持 `-DUI_BACKEND=NATIVE` 和 `SQUARELINE` 双 UI 后端一键切换；  
> 第二，针对环形缓冲、文件锁数据库、异步 HTTP、UDP 和存储模块都写了独立单元测试，并在 PC 端开启 **ASan/LSan** 跑通了百条并发群聊粘包压测，确保零内存泄漏、零编译警告；  
> 第三，针对 RK3568 Buildroot 旧版 glibc 环境完成了 `aarch64 -static` 全静态交叉编译，通过 NFS 部署到真机跑通了全部功能。我的演示和讲解到此结束，请老师/面试官提问！”

### ② 对应构建与测试源码
- **顶层构建矩阵**：`CMakeLists.txt`（支持 `PC / RK3568` × `NATIVE / SQUARELINE` × `ENABLE_ASAN` × `RK3568_STATIC`）
- **交叉编译与部署**：`cmake/rk3568_toolchain.cmake`、`scripts/deploy_rk3568.sh`
- **单元测试集**：`tests/test_ring_buffer.c`、`test_db_file.c`、`test_http_service.c`、`test_udp_and_store.c`、`cli_client.c`

---

## 附录：按功能速查的高频追问与高分答法

| 老师/面试官追问哪个功能 | 高频问题 | 30 秒高分答法（直击源码） |
| :--- | :--- | :--- |
| **启动与字体** | 开发板怎么渲染中文的？图标怎么不乱码？ | PC 用 FreeType，RK3568 静态编译下用 `mmap` 零拷贝映射 `zh_sans.ttf`，5 个字号共享同一份只读内存交给 TinyTTF；再给每档字体设 `fallback = &lv_font_montserrat_XX`，缺失的 `LV_SYMBOL_*` 自动回退渲染。 |
| **登录与网络** | TCP 粘包、半包、脏字节怎么处理的？ | 12 字节 packed 大端包头（魔数 `0xAA55AA55` + 长度）+ 环形缓冲区。先 `rb_peek` 预读包头，魔数错就 `rb_consume(1)` 单字节滑动重同步，长度不够就 `break` 等半包，凑齐整帧再消费；128KB 缓冲满则断开防恶意攻击。 |
| **并发与防卡顿** | 为什么不会出现多线程操作 LVGL 崩溃？ | 严守单线程渲染原则：TCP/UDP/HTTP 线程只负责收发和 `cJSON` 解析，组装成纯数据 `ui_event_t` 写入加锁环形队列（容量 32），主线程 30ms `lv_timer` 每次最多消费 8 条，既保安全又防消息洪峰掉帧。 |
| **天气与 AI** | 开发板 `-static` 编译为什么还能查天气、问 AI？ | 静态链接下 glibc `getaddrinfo` 缺 `libnss_dns.so`，所以我手写了 RFC 1035 UDP DNS 解析天气域名 + 原生 `HTTP/1.1`（含 `chunked` 解码）；板端无 `libcurl`，AI 提问通过 `CMD_AI_CHAT_REQ` 交给 Ubuntu 服务端异步线程代发 DeepSeek。 |
| **聊天气泡与存储** | 聊天久了开发板会不会 OOM？历史记录怎么加载快？ | 单会话气泡达 50 条时 `enforce_bubble_limit()` 自动 `lv_obj_delete` 最早控件；所有消息均按会话文件 `flock` 落盘，切换会话时 `chat_store_load_recent()` 先 `lseek(SEEK_END)` 算总条数，直接跳到末尾倒数第 20 条 $O(1)$ 读取。 |
| **音视频与歌词** | MPlayer 和 LVGL 同时写 `/dev/fb0` 怎么不花屏？歌词怎么同步？ | 全屏影院严格留出上下 60px 栏 + 中间 1024×480 视口，与 `mplayer -vo fbdev2 -vf scale=1024:480` 像素对齐；启播前先 `lv_refr_now` 刷栏，开抽屉自动 `SIGSTOP` 暂停；歌词用 POSIX `<regex.h>` 解析 `.lrc`，120ms 定时器拿单调时钟毫秒进度做二分查找。 |
| **图片上传头像** | 手机几千万像素 JPG 传上来不会爆内存吗？ | 用 `TJpgDec` 流式按 MCU 块解码，在 `jpg_out_cb` 回调里边解码边判断是否落在居中正方形内，直接累加到 64×64 像素桶求平均，全程只占约 68KB 恒定内存。 |
| **后续优化方向** | 如果继续往生产级优化，你会改哪里？ | ① 服务端 `send_all()` 的 `EAGAIN` 短退避可改为每连接独立 `tx_buf` + 动态注册 `EPOLLOUT`；② 服务端 AI 代理的多轮历史按 `account` 隔离（当前多板共享）；③ 用户密码改加盐哈希、通信层升级 TLS 加密。 |
