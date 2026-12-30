# Demo 客户端开发笔记：摄像头接入、信号槽日志与模式联动

> 本文整理自 `Demo/Client`（FaceGate 员工考勤与门禁终端）开发过程中的设计讨论与 Qt6 核心知识点，涵盖摄像头模块化设计、`QtMultimedia` 默认摄像头调用、自定义信号与日志回执、以及基于 `enum class` 与互斥按钮组的模式联动原理。

---

## 一、客户端摄像头为何要拆成独立文件？

在客户端开发中，**强烈建议新建独立类与文件**（如 `Client/camera/camera_worker.h` 与 `camera_worker.cpp`），而不是把摄像头逻辑直接写进 `client.cpp`。

### 核心原因
1. **避免主线程卡顿与架构耦合**：摄像头采集、图像转换、JPEG 编码及后续人脸检测都属于独立职责；抽离为 `QObject` 子类后，未来若切换到 OpenCV 采集，可随时 `moveToThread` 放入子线程。
2. **控制 `Client` 复杂度**：`Client` 已经承担大量界面布局、模式切换、TCP 通信、审批弹窗与回执展示，拆分模块能避免变成臃肿的“上帝类”。
3. **多业务复用抓拍**：上班打卡、下班打卡、门禁刷脸开锁、员工入职注册都需要获取当前帧或 JPEG 字节流，由摄像头类统一缓存并提供接口最干净。
4. **便于替换底层实现**：只要对外信号槽（`frameReady`、`statusChanged`、`errorOccurred`）保持不变，底层在 `QtMultimedia` 与 OpenCV 之间切换时，`Client` 代码几乎无需改动。

### 职责划分
- **`CameraWorker`（设备与采集层）**：打开/关闭默认摄像头、接收视频帧转为 `QImage`、缓存最新帧并按需编码为 JPEG、向上汇报状态与错误。
- **`Client`（UI 调度层）**：通过 `initCamera()` 绑定信号槽；收到 `frameReady` 缩放显示到 `m_lblVideoPreview`；收到状态/错误信号后更新状态提示和回执列表。

---

## 二、Qt Creator 新建类配置与 CMake 依赖

### 1. Qt Creator「Define Class」弹窗选项
创建 `CameraWorker` 时：
- **Class name**：推荐大驼峰 `CameraWorker`（文件名可保持 `camera_worker.h` / `camera_worker.cpp`）。
- **Base class**：选择 **`QObject`**（不要保留 `<Custom>`）。
- **勾选项**：
  - `[x]` `Include QObject`
  - `[x]` `Add Q_OBJECT`（使用信号槽机制必备）
  - 其余 `QWidget`、`QMainWindow`、`QQuickItem`、`QSharedData`、`Add QML_ELEMENT` **全部不勾**（纯逻辑控制类，不是窗口控件）。

### 2. `CMakeLists.txt` 模块依赖
因为画面通过 `QVideoSink` 转成 `QImage` 显示在现有的 `QLabel` 上，只需要链接 `Multimedia`（无需 `MultimediaWidgets`）：

```cmake
find_package(Qt6 6.5 REQUIRED COMPONENTS Core Widgets Multimedia)

qt_add_executable(Client
    WIN32 MACOSX_BUNDLE
    main.cpp
    client.cpp
    client.h
    client.ui
    camera/camera_worker.h
    camera/camera_worker.cpp
)

target_link_libraries(Client
    PRIVATE
        Qt::Core
        Qt::Widgets
        Qt6::Multimedia
)
```

---

## 三、Qt6 `QtMultimedia` 调用默认摄像头

设备上只有一个摄像头时，使用 Qt6 多媒体三件套即可完成实时预览与抓拍：

```text
QCamera（默认摄像头） ──▶ QMediaCaptureSession（采集会话） ──▶ QVideoSink（接收帧转 QImage）
```

> **线程说明**：Qt6 的 `QCamera` 底层本身是异步采集的，不会阻塞 UI 主线程事件循环，因此**不需要**强行将它 `moveToThread` 到子线程，直接挂在 `Client` 对象树下最稳定。

### 关键实现要点
1. **获取默认摄像头（带兜底）**：
   先取 `QMediaDevices::defaultVideoInput()`；若某些 Linux 环境下默认标志为空，则兜底取 `QMediaDevices::videoInputs().first()`。
2. **可选固定分辨率**：
   遍历 `device.videoFormats()` 查找 `640x480` 后调用 `m_camera->setCameraFormat(fmt)`。
3. **帧回调与最新帧缓存**：
   连接 `QVideoSink::videoFrameChanged`，检查 `frame.isValid()` 后调用 `frame.toImage()`，缓存到 `m_latestFrame` 并 `emit frameReady(img)`。
4. **抓拍为 JPEG**：
   `captureJpeg(int quality = 85)` 使用 `QBuffer` 将 `m_latestFrame` 保存为 `"JPEG"` 字节流，大幅减小 TCP 传输体积。
5. **析构释放设备**：
   在 `~CameraWorker()` 中调用 `stop()`，防止退出后 `/dev/video0` 被持续占用。
6. **`QLabel` 预览不撑大窗口**：
   在 `buildUi()` 中对 `m_lblVideoPreview` 设置 `setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Ignored)`，收到 `frameReady` 后等比缩放：

```cpp
const QPixmap pix = QPixmap::fromImage(frame).scaled(
    m_lblVideoPreview->size(),
    Qt::KeepAspectRatio,
    Qt::SmoothTransformation);
m_lblVideoPreview->setPixmap(pix);
```

---

## 四、`emit errorOccurred` 自定义信号用法与 `QListWidget` 日志回执

### 1. 自定义信号完整三步法
`emit` 本身是一个给阅读者看的关键字宏，真正干活的是 Qt 的元对象编译器（`moc`）自动生成的信号实现。

1. **在发送方 `.h` 的 `signals:` 下声明（只声明，不要写实现）**：
   ```cpp
   signals:
       void errorOccurred(const QString &errorText);
   ```
2. **在发送方 `.cpp` 中用 `emit` 触发（或转发底层信号）**：
   ```cpp
   if (device.isNull()) {
       emit errorOccurred("未检测到可用摄像头设备");
       return false;
   }

   // 将 Qt 官方 QCamera::errorOccurred 转发为 CameraWorker 自己的 errorOccurred
   connect(m_camera, &QCamera::errorOccurred,
           this, [this](QCamera::Error, const QString &errorString) {
               emit errorOccurred(QString("摄像头异常: %1").arg(errorString));
           });
   ```
3. **在接收方（`Client`）先 `connect`，再 `start()`**：
   ```cpp
   m_cameraWorker = new CameraWorker(this);

   connect(m_cameraWorker, &CameraWorker::errorOccurred,
           this, [this](const QString &err) {
               m_lblDetectorHint->setText(err);
               appendLog(err, true);
           });

   m_cameraWorker->start(); // 必须在 connect 之后调用！
   ```

### 2. 三个高频踩坑点
- **先 `start()` 后 `connect()`**：若 `start()` 同步触发 `emit errorOccurred(...)`，此时尚未建立连接，错误消息会直接丢失。
- **在 `.cpp` 手写信号函数体**：会导致链接阶段报重复定义（`multiple definition`）。
- **把 `QListWidget*` 传进工作类直接操作**：破坏解耦，且在多线程场景下直接操作 UI 控件会直接崩溃；正确做法始终是“工作类发信号 + UI 类在槽函数里更新控件”。

### 3. 封装 `QListWidget` 日志输出（`appendLog`）
通过信号槽把日志挂到 `m_listLogs` 完全可行且是最佳实践。建议统一封装时间戳、错误标红、条数上限和自动滚底：

```cpp
void Client::appendLog(const QString &msg, bool isError)
{
    const QString line = QString("[%1] %2")
                             .arg(QTime::currentTime().toString("HH:mm:ss"), msg);

    auto *item = new QListWidgetItem(line);
    if (isError) {
        item->setForeground(Qt::red);
    }
    m_listLogs->addItem(item);

    while (m_listLogs->count() > 200) {
        delete m_listLogs->takeItem(0);
    }
    m_listLogs->scrollToBottom();
}
```

---

## 五、考勤 / 门禁模式联动（`enum class` + 互斥 `QButtonGroup`）

### 1. 应该写在哪里？
模式按钮联动属于**纯 UI 控件间的状态同步**，直接写在 `Client`（`client.h` / `client.cpp`）中即可，无需单独建文件。建议把按钮连接统一放在 `initConnections()`，界面切换逻辑放在 `applyMode(...)`，让 `buildUi()` 保持只负责布局。

### 2. 使用强类型枚举 `enum class`
在 `client.h` 中定义枚举（比 `bool` 语义更清晰、易于扩展）：

```cpp
enum class Mode {
    Attendance = 0, // 考勤模式
    AccessGate = 1  // 门禁模式
};
```

### 3. 在 `initConnections()` 中配合 lambda 绑定（推荐写法）
为每个模式按钮分别连接 `toggled(bool checked)`，仅在 `checked == true` 时调用 `applyMode(...)`：

```cpp
connect(m_btnAttendanceMode, &QPushButton::toggled,
        this, [this](bool checked) {
            if (checked) {
                applyMode(Mode::Attendance);
            }
        });

connect(m_btnAccessMode, &QPushButton::toggled,
        this, [this](bool checked) {
            if (checked) {
                applyMode(Mode::AccessGate);
            }
        });

applyMode(Mode::Attendance); // 启动时同步初始 UI 状态
```

在 `applyMode(Mode mode)` 中通过 `switch (mode)` 统一更新标题、提示语以及下方按钮启用状态（`setEnabled`）。

### 4. 原理剖析：为什么只监听一个按钮也能控制两种模式？

在二选一场景中，下面这种简写也能实现双向切换：

```cpp
connect(m_btnAttendanceMode, &QPushButton::toggled,
        this, [this](bool checked) {
            applyMode(checked ? Mode::Attendance : Mode::AccessGate);
        });
```

**背后机制如下**：
- 两个按钮已加入 `QButtonGroup` 且设置了 `setExclusive(true)`（互斥单选），二者状态如同跷跷板，永远一真一假。
- 当点击 **门禁按钮** 时，虽然你没有点击考勤按钮，但 `QButtonGroup` 会自动把考勤按钮取消选中（状态由 `true` → `false`）。
- **`toggled(bool)` 监听的是“选中状态变化”**，因此考勤按钮被迫弹起时会自动发出 `toggled(false)`，触发三目运算符切到 `Mode::AccessGate`。

| 对比维度 | `toggled(bool)` | `clicked(bool)` |
| :--- | :--- | :--- |
| 点击另一个互斥按钮时，原按钮是否触发 | **会**（发出 `toggled(false)`） | **不会**（只对被点击按钮触发） |
| 代码调用 `setChecked(true)` 是否触发 | **会** | **不会** |
| 重复点击已选中按钮是否重复触发 | **不会**（状态未变） | **会** |

**两种写法对比**：
- **一条 `connect` + 三目运算符**：仅适用于互斥组内**恰好只有 2 个按钮**的情况；一旦增加第 3 个模式按钮，原按钮发出 `toggled(false)` 时无法区分切换到了哪一个新模式。
- **每个按钮各自 `toggled` + `if (checked)`**（或使用 `QButtonGroup::idToggled` 绑定枚举 ID）：无论 2 个还是多个模式都成立，可读性与扩展性最好。

---

## 六、摄像头跑通后的整体开发路线图

1. **客户端本地交互闭环**：
   - 1 秒周期 `QTimer` 刷新顶部时钟 `m_lblClock`；
   - 考勤 / 门禁模式联动（`initConnections` + `applyMode`）；
   - 绑定打卡/门禁按钮抓拍测试（`captureJpeg()` + 回执日志）。
2. **双端 TCP 通信与协议**：
   - 客户端 `network/tcp_client.*` 与服务端 `network/tcp_server.*`；
   - 长度前缀封包/拆包（防止发图黏包）；
   - 优先打通“服务端全员广播 → 客户端实时接收显示”验证链路。
3. **服务端核心底座**：
   - SQLite 数据库模块（`db/database_manager.*`）：员工档案、特征库、考勤记录、审批队列；
   - 人脸识别引擎（`face/face_engine.*`）：YuNet 检测 + SFace 128D 特征提取与余弦相似度比对 + 阈值滑块联动。
4. **全业务闭环串通**：
   - 员工入职注册（表单 + 拍照）→ 管理员审批 → 特征入库；
   - 上下班打卡 / 门禁开锁 → 服务端比对与规则校验（防连刷/迟到）→ 返回结果刷新客户端状态栏；
   - 请假 / 离职 / 出差备用金申请与审批回执。
