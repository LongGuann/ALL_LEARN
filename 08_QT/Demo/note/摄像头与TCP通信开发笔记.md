# FaceGate Demo 摄像头与 TCP 通信开发笔记

本文档整理自 `Demo/Client` 与 `Demo/Server` 开发过程中的设计决策、Qt6 实现要点、常见踩坑与已落地的代码结构，便于后续复习与继续迭代。

---

## 一、模块拆分与 Qt Creator 新建类规范

### 1. 为什么要把摄像头与网络拆成独立文件？
将硬件采集、网络通信从主窗口 `Client` / `Server` 中拆分为独立类（`CameraWorker`、`tcpClient`、`tcpServer`），核心原因有四点：

1. **避免主窗口变成“上帝类”**：UI 布局本身已有 200+ 行，后续还要承接弹窗业务、日志回执与状态刷新，拆出独立模块可保持窗口类职责清晰。
2. **多业务复用**：`上班打卡`、`下班打卡`、`门禁刷脸开锁`、`录入员工信息` 四个场景都需要获取当前摄像头截图，由 `CameraWorker` 统一缓存最新帧并提供 `captureJpeg()` 即可。
3. **防止卡顿与线程安全**：通过 Qt 信号槽解耦，底层模块不直接操作任何 UI 控件（如 `QListWidget`），后续如需迁移到子线程（`moveToThread`）也无需大改界面代码。
4. **便于替换底层实现**：只要对外信号槽不变，底层在 `QtMultimedia` 与 OpenCV 之间切换时，UI 层几乎无需修改。

### 2. Qt Creator 新建类弹窗怎么选？

| 模块类 | 基类（Base class） | 勾选项 | 说明 |
| :--- | :--- | :--- | :--- |
| `CameraWorker` | `QObject` | `Include QObject`、`Add Q_OBJECT` | 纯设备控制类，非界面控件，不勾 `QWidget`/`QMainWindow` |
| `tcpClient` | `QObject` | `Include QObject`、`Add Q_OBJECT` | 内部组合持有 `QTcpSocket*` 与 `QTimer*` |
| `tcpServer` | `QObject` | `Include QObject`、`Add Q_OBJECT` | 内部组合持有 `QTcpServer*` 与客户端列表 |
| 纯协议/工具类（可选） | 无（`<Custom>` 留空） | 全不勾 | 若只放常量、结构体和纯函数，不需要信号槽 |

> **组合优于继承**：`tcpClient` / `tcpServer` 建议继承 `QObject` 并在内部作为成员变量持有 `QTcpSocket*` / `QTcpServer*`，而不是直接继承 `QTcpSocket` / `QTcpServer`，这样更容易封装自动重连、拆包和连接池管理。

### 3. `CMakeLists.txt` 依赖配置
- **客户端 (`Demo/Client/CMakeLists.txt`)**：
  ```cmake
  find_package(Qt6 6.5 REQUIRED COMPONENTS Core Widgets Multimedia Network)
  target_link_libraries(Client PRIVATE Qt::Core Qt::Widgets Qt6::Multimedia Qt6::Network)
  ```
  > 预览区复用 `QLabel`（`m_lblVideoPreview`）配合 `QVideoSink` 转 `QImage` 显示，因此只需 `Multimedia`，**不需要** `MultimediaWidgets`。
- **服务端 (`Demo/Server/CMakeLists.txt`)**：
  ```cmake
  find_package(Qt6 6.5 REQUIRED COMPONENTS Core Widgets Network)
  target_link_libraries(Server PRIVATE Qt::Core Qt::Widgets Qt6::Network)
  ```

---

## 二、客户端单摄像头调用（Qt6 `QtMultimedia`）

### 1. 核心数据链路
```text
QCamera（默认摄像头） ──▶ QMediaCaptureSession（采集会话） ──▶ QVideoSink（帧回调）
                                                                      │
                                                    videoFrameChanged ▼
                                                  frame.toImage() → m_latestFrame
                                                                      │
                                                       emit frameReady(QImage)
                                                                      ▼
                                                  Client::m_lblVideoPreview->setPixmap(...)
```

- **无需手动开子线程**：Qt6 的 `QCamera` 底层本身是异步采集的，不会阻塞 UI 事件循环，直接挂在主线程 `new CameraWorker(this)` 最稳妥。

### 2. 关键实现细节
- **默认摄像头 + 兜底**：先调用 `QMediaDevices::defaultVideoInput()`；若某些 Linux 环境下返回空，再兜底取 `QMediaDevices::videoInputs().first()`；仍为空则发 `errorOccurred`。
- **分辨率优先匹配 640×480**：启动前遍历 `device.videoFormats()`，找到 `640×480` 格式则调用 `m_camera->setCameraFormat(fmt)`。
- **退出自动释放设备**：在 `~CameraWorker()` 中调用 `stop()`，防止关闭程序后 `/dev/video0` 仍被占用。
- **预览区防撑大**：在 `buildUi()` 中对 `m_lblVideoPreview` 设置 `QSizePolicy::Ignored`，收到帧后按 `m_lblVideoPreview->size()` 以 `Qt::KeepAspectRatio` 等比缩放。
- **按需抓拍 JPEG**：`CameraWorker` 实时缓存最新一帧 `m_latestFrame`，点击打卡/门禁按钮时调用 `captureJpeg(85)` 通过 `QBuffer` 编码为 JPEG 字节流（单张约 20~60 KB）。

---

## 三、Qt 自定义信号 `emit` 与日志区域挂载

### 1. `emit errorOccurred(...)` 的标准 3 步用法
1. **在发送方 `.h` 的 `signals:` 下声明（只声明，不要在 `.cpp` 写实现）**：
   ```cpp
   signals:
       void errorOccurred(const QString &errorText);
   ```
2. **在发送方 `.cpp` 中用 `emit` 广播信号**：
   ```cpp
   if (device.isNull()) {
       emit errorOccurred("未检测到可用摄像头设备");
       return false;
   }
   ```
   > 注意区分 `&QCamera::errorOccurred`（Qt 自带信号）与 lambda 内 `emit errorOccurred(...)`（自己类的自定义转发信号）。
3. **在接收方（`Client`）中先 `connect`，再 `start()`**：
   ```cpp
   m_cameraWorker = new CameraWorker(this);
   connect(m_cameraWorker, &CameraWorker::errorOccurred,
           this, [this](const QString &err) {
               m_lblDetectorHint->setText(err);
               appendLog("[Error] " + err, true);
           });
   m_cameraWorker->start();
   ```

### 2. 三个高频踩坑点
- **顺序不能反**：如果先 `start()` 后 `connect()`，`start()` 内立即触发的错误信号会丢失。
- **不要手写信号函数体**：信号实现由 Qt `moc` 自动生成，手写会导致链接重定义错误。
- **不要把 `QListWidget*` 传进工作类直接操作**：应始终通过信号回传给 `Client`，由主窗口统一写入日志控件。

### 3. `QListWidget` 日志封装 (`Client::appendLog`)
封装统一的 `appendLog(const QString &msg, bool isError = false)`：
- 自动拼接 `[HH:mm:ss]` 时间戳；
- `isError == true` 时将条目字体标红（`item->setForeground(Qt::red)`）；
- 限制最多保留 200 条（超出删除第 0 条 `delete m_listLogs->takeItem(0)`）；
- 每次追加后调用 `m_listLogs->scrollToBottom()` 自动滚到最新一行。

---

## 四、双端 TCP 通信与包处理设计

### 1. 传输策略：只发单帧截图，不传视频流
- 摄像头实时画面只在客户端本地渲染预览；
- 仅在用户点击 **上班打卡 / 下班打卡 / 门禁刷脸开锁 / 录入员工** 等回调时，抓拍当前单帧 JPEG，转为 Base64 字符串放入 JSON 发给服务端识别。

### 2. 为什么单张截图仍然需要做“拆包 / 黏包”处理？
以太网单包 MTU 约 1.4 KB，一张 30 KB 的静态 JPEG 截图在 TCP 字节流中仍会被底层拆成 20 多个小包到达；同时短时间内连续发送广播和回执也可能黏在同一次 `readyRead` 中。因此接收端必须等一整条消息收齐后再解析。

### 3. 两种包处理方案对比

| 方案 | 封包格式 | 优点 | 适用场景 |
| :--- | :--- | :--- | :--- |
| **方案 A：4 字节长度头** | `[4字节大端 quint32 长度] + [JSON]` | 通用二进制协议，适合任意原始二进制帧 | 协议复杂、需传原始二进制流 |
| **方案 B：换行符分隔 JSON（本项目采用）** | `[Compact JSON] + '\n'` | 代码极简（3 行发送 + 7 行接收），免 `QDataStream` 与手动缓存切片 | JSON + Base64 图片传输，长连接广播与请求/回执 |

> **方案 B 安全原因**：`QJsonDocument::Compact` 生成的 JSON（内部换行会转义为 `\n` 两个字符）以及 `QByteArray::toBase64()` 默认编码结果均**不包含真实换行字节 `0x0A`**。Qt 的 `QTcpSocket` 内部缓冲区会自动累积字节，直到收到 `\n` 才让 `canReadLine()` 返回 `true`。

#### 最终落地的核心收发代码
- **发送端**：
  ```cpp
  QByteArray data = QJsonDocument(obj).toJson(QJsonDocument::Compact);
  data.append('\n');
  return socket->write(data) != -1;
  ```
- **接收端**：
  ```cpp
  while (socket->canReadLine()) {
      const QByteArray line = socket->readLine().trimmed();
      if (line.isEmpty()) continue;

      QJsonParseError err;
      const QJsonDocument doc = QJsonDocument::fromJson(line, &err);
      if (err.error == QJsonParseError::NoError && doc.isObject()) {
          emit messageReceived(doc.object()); // Server 端同步带上 client 指针
      }
  }
  ```

### 4. 已约定的基础 JSON 消息格式（端口 `9000`）

| `type` | 方向 | 示例内容 | 用途 |
| :--- | :--- | :--- | :--- |
| `broadcast` | Server → 全体 Client | `{"type":"broadcast","text":"明天下午2点开会"}` | 全员系统广播通知 |
| `verify_face` | Client → Server | `{"type":"verify_face","action":"上班打卡","image":"<Base64 JPEG>"}` | 上传单帧抓拍图发起人脸核验 |
| `verify_ack` | Server → 单个 Client | `{"type":"verify_ack","action":"上班打卡","ok":true,"score":0.0,"message":"..."}` | 返回核验结果与相似度 |

---

## 五、已落地文件清单与联调检查

### 1. 本阶段涉及的核心文件
- **客户端 (`Demo/Client`)**
  - `camera/camera_worker.h` / `camera/camera_worker.cpp`：默认摄像头采集、640×480 格式选择、帧信号与 JPEG 抓拍。
  - `network/tcp_client.h` / `network/tcp_client.cpp`：TCP 长连接、3 秒自动重连（区分主动断开与异常断线）、按行 JSON 收发。
  - `client.h` / `client.cpp`：实时时钟、考勤/门禁模式切换、摄像头预览绑定、日志封装 `appendLog()`、TCP 接入与点击抓拍上传。
- **服务端 (`Demo/Server`)**
  - `network/tcp_server.h` / `network/tcp_server.cpp`：端口监听、在线客户端管理、单发 `sendJson()`、群发 `broadcastJson()`、按行 JSON 接收。
  - `server.h` / `server.cpp`：启动监听 `9000`、实时在线人数刷新、全员广播发送与历史记录、阈值滑块联动、接收 `verify_face` 并回发 `verify_ack`。

### 2. 双端联调验证清单
1. **启动与连接**：先启 `Server`（顶部显示 `监听中 :9000 · 在线 0 台`），再启 `Client`（双端变为 `在线 1 台` 与 `TCP 已连接`）。
2. **断线自动重连**：关闭 `Server` 后 `Client` 显示 `TCP 未连接`；重启 `Server` 后 3 秒内自动恢复连接。
3. **全员广播**：在 `Server` 输入通知并点击 `广播信息`，`Client` 广播条与本机操作回执实时刷新。
4. **抓拍大图往返**：在 `Client` 点击 `上班打卡 / 下班打卡 / 门禁刷脸开锁`，`Server` 完整拆出 Base64 图片并返回大小回执，证明单帧传图链路稳定。

---

## 六、后续开发路线
1. **服务端数据库 (`Server/db/database_manager`)**：使用 SQLite 持久化员工档案（含 128D 特征）、考勤记录、审批申请与广播历史，联动考勤日历和员工明细表。
2. **服务端人脸引擎 (`Server/face/face_engine`)**：接入 OpenCV YuNet（人脸检测）+ SFace（128D 特征提取与余弦比对），替换 `verify_face` 中的占位回执并接入阈值滑块、60 秒防连刷与 09:00 迟到判定。
3. **业务弹窗与审批闭环**：补全客户端入职注册、请假、离职、出差备用金申请表单，通过现有 TCP 通道与服务端待办审批队列打通闭环。
