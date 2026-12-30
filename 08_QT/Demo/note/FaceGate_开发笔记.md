# FaceGate (Demo) 开发笔记与架构整理

本文档整理了 `Demo`（`Client` + `Server`）在实现**摄像头采集、自定义信号槽日志、双端开发路线、以及服务端 SQLite 数据库接入**过程中的核心设计、实现要点与踩坑总结。

---

## 一、项目目录结构（当前）

```text
Demo/
├── Client/
│   ├── CMakeLists.txt
│   ├── main.cpp / client.h / client.cpp / client.ui
│   ├── camera/
│   │   ├── camera_worker.h      # 独立摄像头采集与抓拍模块（QtMultimedia）
│   │   └── camera_worker.cpp
│   └── network/
│       ├── tcp_client.h         # TCP 客户端（断线重连 + 按行 JSON 协议）
│       └── tcp_client.cpp
└── Server/
    ├── CMakeLists.txt
    ├── main.cpp / server.h / server.cpp / server.ui
    ├── network/
    │   ├── tcp_server.h         # TCP 服务端（多客户端管理 + 单发/群发）
    │   └── tcp_server.cpp
    ├── db/
    │   ├── database_manager.h   # SQLite 建表、结构体与 CRUD 封装
    │   ├── database_manager.cpp
    │   └── facegate.db
    ├── face/
    │   ├── face_engine.h        # 人脸检测与识别引擎（YuNet + SFace）
    │   └── face_engine.cpp
    └── models/
        ├── face_detection_yunet_2023mar.onnx
        └── face_recognition_sface_2021dec.onnx
```

---

## 二、客户端摄像头模块设计（`CameraWorker`）

### 1. 为什么要拆成独立文件？
- **解耦与防膨胀**：`Client` 负责界面展示和业务调度；摄像头采集、格式转换与抓拍单独放在 `camera/camera_worker.h/.cpp`，避免 `client.cpp` 变成臃肿的“上帝类”。
- **多业务复用**：`上班打卡`、`下班打卡`、`门禁刷脸开锁`、`录入员工信息` 都需要取画面或抓拍 JPEG，由独立模块统一提供 `latestFrame()` / `captureJpeg()`。
- **便于替换底层**：对外只暴露信号槽，将来在 `QtMultimedia` 和 `OpenCV` 之间切换时，界面层几乎不用改。

### 2. Qt Creator 新建类与 CMake 依赖
- **新建类（Define Class）配置**：
  - `Class name`：使用大驼峰 **`CameraWorker`**（文件名保持 `camera_worker.h/.cpp`）。
  - `Base class`：选择 **`QObject`**。
  - 只勾选 **`Include QObject`** 和 **`Add Q_OBJECT`**，其余窗口/QML 选项均不勾。
- **`Client/CMakeLists.txt` 依赖**：
  - 预览区使用的是 `QLabel`（`m_lblVideoPreview`），配合 `QVideoSink` 转 `QImage`，因此只需链接 **`Qt6::Multimedia`**，无需 `MultimediaWidgets`：
    ```cmake
    find_package(Qt6 6.5 REQUIRED COMPONENTS Core Widgets Multimedia Network)
    target_link_libraries(Client PRIVATE Qt::Core Qt::Widgets Qt6::Multimedia Qt6::Network)
    ```

### 3. Qt6 `QtMultimedia` 默认摄像头核心链路
单摄像头场景只需要 Qt6 三件套，且底层采集本身是异步非阻塞的，**无需手动 `moveToThread`**：

```text
QCamera（默认摄像头） ──▶ QMediaCaptureSession（采集会话） ──▶ QVideoSink（videoFrameChanged）
                                                                         │
                                                                    frame.toImage()
                                                                         │
                                                   ┌─────────────────────┴─────────────────────┐
                                                   ▼                                           ▼
                                         缓存 m_latestFrame                           emit frameReady(img)
                                        供 captureJpeg() 抓拍                         Client 缩放显示到 QLabel
```

- **默认设备兜底**：优先用 `QMediaDevices::defaultVideoInput()`；若某些 Linux 环境下返回空，兜底取 `QMediaDevices::videoInputs().first()`。
- **分辨率设置**：可遍历 `device.videoFormats()` 挑选 `640×480` 后调用 `m_camera->setCameraFormat(fmt)`。
- **资源释放**：在 `~CameraWorker()` 中调用 `stop()`，防止窗口关闭后摄像头设备仍被占用。
- **预览缩放防撑大窗口**：`m_lblVideoPreview` 设置 `QSizePolicy::Ignored`，收到帧后按 `m_lblVideoPreview->size()` 做 `Qt::KeepAspectRatio` 等比缩放。

---

## 三、Qt 自定义信号槽与日志区域（`emit errorOccurred`）

### 1. 自定义信号完整 3 步
1. **在发送方 `.h` 的 `signals:` 下声明（只声明，不要在 `.cpp` 写实现）**：
   ```cpp
   signals:
       void errorOccurred(const QString &errorText);
   ```
2. **在发送方 `.cpp` 用 `emit` 触发**：
   ```cpp
   emit errorOccurred("未检测到可用摄像头设备");
   ```
   > 注意区分：`&QCamera::errorOccurred` 是 Qt 官方类的信号，lambda 内 `emit errorOccurred(...)` 发的是 `CameraWorker` 自己的转发信号。
3. **在接收方 `Client` 中绑定（必须先 `connect`，再 `start()`）**：
   ```cpp
   m_cameraWorker = new CameraWorker(this);
   connect(m_cameraWorker, &CameraWorker::errorOccurred, this, [this](const QString &err) {
       m_lblDetectorHint->setText(err);
       appendLog("[Error] " + err, true);
   });
   m_cameraWorker->start();
   ```

### 2. 日志挂到 `QListWidget` 的最佳实践
- **不要**把 `QListWidget*` 传进 `CameraWorker` 直接操作（既强耦合，又在多线程下不安全）；统一通过信号槽交由 `Client::appendLog()` 写入。
- `appendLog(const QString &msg, bool isError = false)` 实用细节：
  - 统一拼接时间戳 `[HH:mm:ss]`；
  - `isError` 时设红色字体 `item->setForeground(Qt::red)`；
  - 限制最大条数（如 200 条，`delete m_listLogs->takeItem(0)`）防长时间运行内存增长；
  - 调用 `m_listLogs->scrollToBottom()` 自动滚到最新行；
  - 可选 `m_listLogs->setWordWrap(true)` 防止长日志被右侧截断。

---

## 四、服务端 SQLite 数据库接入（`DatabaseManager`）

### 1. CMake 依赖与初始化避坑
- 在 `Server/CMakeLists.txt` 加入 **`Qt6::Sql`**。
- **4 个常见坑**：
  1. **命名连接必须传 `m_database`**：使用 `QSqlDatabase::addDatabase("QSQLITE", "facegate_conn")` 后，每条查询都必须写 **`QSqlQuery query(m_database);`**，不能写无参 `QSqlQuery query;`。
  2. **构建目录与路径问题**：Qt Creator 运行目录在 `build/.../`，不要直接传 `"db/facegate.db"` 相对路径；建议用 `QCoreApplication::applicationDirPath() + "/data/facegate.db"` 或明确的绝对路径，并提前 `mkpath`。
  3. **正确关闭连接防警告**：先 `m_database.close()`，再置空 `m_database = QSqlDatabase()`，最后才调用 `QSqlDatabase::removeDatabase(m_connectionName)`。
  4. **避免 `.h` / `.cpp` 不一致**：方法不要误放在 `signals:` 下；析构函数声明后必须写实现。

### 2. SQLite 关键知识点（`PRAGMA` 与 `id` 主键）
- **`PRAGMA foreign_keys = ON;`**
  SQLite 默认**不启用**外键检查，必须每次打开连接后手动开启，建表时的 `FOREIGN KEY ... ON DELETE CASCADE` 才会真正生效，防止脏数据。
- **`PRAGMA journal_mode = WAL;`**
  启用预写日志模式：读写不互斥（开着 DB Browser 看表时服务端写入也不易报 `database is locked`），写入更快、崩溃不易损库。运行时旁边的 `-wal` / `-shm` 临时文件属正常现象。
- **`id INTEGER PRIMARY KEY AUTOINCREMENT` 的取舍**：
  - `approvals`（审批表）：**必须保留**，天然充当界面第一列的「申请编号」，审批更新时靠 `id` 定位。
  - `broadcast_logs`（广播表）：**建议保留**，用 `ORDER BY id DESC` 保证同一秒内多条广播顺序稳定。
  - `employees` / `attendance_records`：若 `emp_no` 或 `(emp_no, work_date)` 绝对唯一且不修改，也可以省掉 `id` 直接做主键；但 SQLite 普通表底层本来就有隐藏 `rowid`，留着几乎不占额外空间。
  - `AUTOINCREMENT` 本身可省，加上只是保证删除最大号后不再复用旧编号。

### 3. 四张核心表结构
1. **`employees`（员工与 128D 人脸特征表）**：`id`, `emp_no (UNIQUE)`, `name`, `id_card`, `phone`, `address`, `face_feature (BLOB)`, `is_active`, `created_at`
2. **`attendance_records`（每日考勤表）**：`id`, `emp_no`, `work_date`, `clock_in_time`, `clock_out_time`, `status`, `similarity`, `UNIQUE(emp_no, work_date)`, 外键关联 `employees(emp_no)`
3. **`approvals`（4 类待办审批共用表）**：`id`, `apply_type (register/leave/resign/advance)`, `emp_no`, `name`, `payload_json`, `face_image (BLOB)`, `status (pending/approved/rejected)`, `created_at`
4. **`broadcast_logs`（全员广播历史表）**：`id`, `content`, `sent_count`, `created_at`

### 4. 结构体与已封装的 CRUD 接口清单
原则：**SQL 全部收口在 `DatabaseManager` 内**，统一使用 `query.prepare(...)` + `bindValue(...)` 参数绑定；`Server` 只通过结构体交互。

- **结构体**：`BroadcastRecord`、`EmployeeRecord`、`DailyAttendanceRow`、`ApprovalRecord`
- **已实现方法（[database_manager.cpp](Server/db/database_manager.cpp)）**：

| 分类 | 接口 | 核心逻辑说明 |
| :--- | :--- | :--- |
| 连接管理 | `open()` / `close()` / `isOpen()` / `lastError()` | 命名连接管理 + `initTables()` 建表 |
| 广播日志 | `addBroadcastLog()` / `listBroadcastLogs()` | 写入广播并按 `id DESC` 拉取最近记录 |
| 员工底库 | `addEmployee()` / `deactivateEmployee()` | 入职插入（`BLOB` 存特征）/ 离职置 `is_active = 0` |
| 员工底库 | `activeEmployeeCount()` / `loadActiveEmployees()` | 统计在职人数 / 加载在职员工特征底库 |
| 每日考勤 | `listDailyAttendance(date)` | `employees LEFT JOIN attendance_records`，无记录用 `COALESCE` 自动算 `缺勤` |
| 每日考勤 | `recordClockIn()` / `recordClockOut()` | `ON CONFLICT(emp_no, work_date) DO UPDATE` 实现当天打卡 Upsert |
| 待办审批 | `insertApproval()` | 插入审批申请并返回自增编号 `lastInsertId()` |
| 待办审批 | `listPendingApprovals(type)` / `updateApprovalStatus(id, status)` | 按类型查 `pending` 队列 / 更新为 `approved` 或 `rejected` |

### 5. `DatabaseManager` 接入 `Server` 界面要点
- `Server::initDB()` 打开数据库后：
  1. 绑定日历切换：`connect(m_calendar, &QCalendarWidget::selectionChanged, ...)` 调用 `refreshDailyAttendance(m_calendar->selectedDate())`；
  2. 启动即调用 `refreshBroadcastHistory()`、`refreshGalleryCount()`、`refreshDailyAttendance(m_calendar->selectedDate())` 恢复历史数据显示。
- `refreshDailyAttendance(const QDate &date)` 的参数传 **`m_calendar->selectedDate()`**（或在强制刷新今天时传 `QDate::currentDate()`），同时刷新：
  - `m_lblSelectedDateTitle`
  - `m_tblEmployees`（7 列一一对应 `DailyAttendanceRow`）
  - 顶部统计 `m_lblStatNormal` / `m_lblStatWarning` / `m_lblStatAbsent`
- 点击 `m_btnSendBroadcast` 后补一行 `m_db->addBroadcastLog(text, sent)`，实现重启自动恢复历史广播。

---

## 五、整体开发推进路线（进度清单）

- [x] **阶段 1：客户端本地闭环** — UI 布局、独立 `CameraWorker` 预览与 JPEG 抓拍、实时时钟、考勤/门禁模式切换、日志回执 `appendLog()`。
- [x] **阶段 2：双端 TCP 通信打通** — `tcpClient` / `tcpServer` 按行 JSON 协议、断线自动重连、全员广播、截图 Base64 上传与 `verify_ack` 回执。
- [x] **阶段 3A：服务端 SQLite 数据库** — `DatabaseManager` 初始化建表、4 个结构体与全部 CRUD 方法封装（下一步接完 `Server` 界面刷新即可验收）。
- [ ] **阶段 3B：服务端人脸识别引擎（`FaceEngine`）** — 加载 `YuNet + SFace` ONNX 模型，实现 `extractFeature()` 特征提取与余弦相似度比对，联动 `m_sliderThreshold` 滑块。
- [ ] **阶段 4：串起完整业务闭环**：
  1. **入职注册与审批**：客户端录入表单 + 抓拍照片 → `Server` 入职审批表 → 通过后提取 128D 特征写入 `employees` 并刷新特征库人数；
  2. **刷脸打卡 & 门禁核验**：替换 `verify_face` 占位逻辑，结合余弦阈值、60 秒防连刷冷却、09:00 迟到界限写考勤表并回执真实姓名与分数；
  3. **请假 / 离职 / 出差备用金**：补齐 3 个申请弹窗与对应审批 Tab 的通过/驳回处理。
