# FaceGate（员工考勤与门禁系统）Qt6 开发与排错笔记

> 本文档整理自 `Demo` 项目（`Client` + `Server`）从摄像头接入、TCP 协议设计、业务闭环落地到数据库联调排错的完整过程，方便后续复盘与扩展。

---

## 1. 项目整体架构与模块划分

将界面层与设备、网络、存储、算法模块拆分到独立文件，避免 `Client` / `Server` 演变为难以维护的“上帝类”，同时为后续跨线程和切换底层实现留出空间：

```text
Demo/
├── Client/                         # 员工考勤与门禁终端
│   ├── client.h / client.cpp       # 主界面布局、模式切换、弹窗触发、信号衔接
│   ├── camera/
│   │   └── camera_worker.h / .cpp  # Qt6 QtMultimedia 默认摄像头采集与 JPEG 抓拍
│   └── network/
│       └── tcp_client.h / .cpp     # QTcpSocket、断线重连、按 '\n' 拆包的 JSON 收发
└── Server/                         # 人脸考勤后台管理服务器
    ├── server.h / server.cpp       # 审批队列、全员广播、阈值调节、日历与考勤明细
    ├── network/
    │   └── tcp_server.h / .cpp     # QTcpServer 多客户端管理、单发与广播
    ├── db/
    │   └── database_manager.h/.cpp # SQLite 建表、员工档案、考勤记录、审批与广播日志
    ├── face/
    │   └── face_engine.h / .cpp    # OpenCV YuNet 人脸检测 + SFace 128D 特征提取与比对
    └── models/                     # YuNet / SFace ONNX 模型文件
```

---

## 2. 客户端摄像头模块设计（Qt6 `QtMultimedia`）

### 2.1 为什么新建独立摄像头类？
1. **避免主界面膨胀与卡顿**：采集、格式转换、JPEG 编码与后续扩展逻辑独立封装，UI 层只管展示 `QImage`。
2. **多业务复用抓拍**：上班打卡、下班打卡、门禁刷脸开锁、入职注册 4 个场景统一调用 `captureJpeg()` 获取最新帧。
3. **底层可替换**：对外只暴露信号槽与精简方法，后续即使从 `QtMultimedia` 切换到 OpenCV `VideoCapture`，`Client` 几乎无需修改。

### 2.2 Qt Creator 新建类与 CMake 依赖
- **新建类弹窗配置**：
  - `Class name`：`CameraWorker`（大驼峰命名，文件名为 `camera_worker.h / .cpp`）
  - `Base class`：**`QObject`**
  - 勾选项：**仅勾选 `Include QObject` 和 `Add Q_OBJECT`**（纯设备控制类不继承 `QWidget`）
- **CMake 依赖**：因为画面转为 `QImage` 显示在现有 `QLabel`（`m_lblVideoPreview`）上，只需引入 `Multimedia`，无需 `MultimediaWidgets`：
  ```cmake
  find_package(Qt6 6.5 REQUIRED COMPONENTS Core Widgets Multimedia)
  target_link_libraries(Client PRIVATE Qt::Core Qt::Widgets Qt6::Multimedia)
  ```

### 2.3 Qt6 单默认摄像头标准链路
```text
QCamera（默认摄像头） ──▶ QMediaCaptureSession（采集会话） ──▶ QVideoSink ──(videoFrameChanged)──▶ frame.toImage() ──▶ emit frameReady(QImage)
```

关键实现要点：
- **无需手动开线程**：Qt6 的 `QCamera` 底层本身异步非阻塞，直接挂在主线程 `new CameraWorker(this)` 最稳妥，避免多媒体对象跨线程隐患。
- **默认设备兜底**：优先取 `QMediaDevices::defaultVideoInput()`；若某些 Linux 环境下返回空，兜底取 `QMediaDevices::videoInputs().first()`。
- **窗口不撑大**：`m_lblVideoPreview` 设置 `QSizePolicy::Ignored`，收到 `frameReady` 后按 `m_lblVideoPreview->size()` 配合 `Qt::KeepAspectRatio` 等比缩放。
- **退出自动释放**：在 `~CameraWorker()` 中调用 `stop()`，防止关闭窗口后摄像头设备仍被占用。

---

## 3. Qt 自定义信号（`emit`）与日志回执规范

### 3.1 `emit errorOccurred(...)` 的 3 步标准用法
1. **发送方 `.h` 只声明信号（不写实现）**：类必须继承 `QObject` 且带 `Q_OBJECT` 宏，函数体由 Qt `moc` 自动生成，手写 `.cpp` 实现会导致重定义链接错误。
   ```cpp
   signals:
       void errorOccurred(const QString &errorText);
   ```
2. **发送方 `.cpp` 触发或转发**：
   ```cpp
   // 主动报错
   emit errorOccurred("未检测到可用摄像头设备");

   // 监听底层 QCamera::errorOccurred 并转发为 CameraWorker::errorOccurred
   connect(m_camera, &QCamera::errorOccurred,
           this, [this](QCamera::Error, const QString &errorString) {
               emit errorOccurred(QString("摄像头异常: %1").arg(errorString));
           });
   ```
3. **接收方先 `connect`，再 `start()`**：如果顺序反了，`start()` 内立即触发的错误信号会因为尚未建立连接而丢失。

### 3.2 `QListWidget` 回执日志的封装建议
- **不要把 `QListWidget*` 传进 `CameraWorker` 直接操作**（会造成底层与 UI 强耦合，多线程下还会直接崩溃），应由 `Client` 在槽函数里统一写日志。
- 封装 `Client::appendLog(const QString &msg, bool isError = false)`，统一完成：
  - 拼接 `[HH:mm:ss]` 时间戳；
  - 错误日志标红（`item->setForeground(Qt::red)`）；
  - 限制最大条数（如保留最近 200 条，`delete m_listLogs->takeItem(0)`）；
  - 自动滚到底部（`m_listLogs->scrollToBottom()`）。

---

## 4. 双端 JSON 通信协议与业务闭环

采用 **紧凑 JSON + 末尾 `\n` 分隔（`QJsonDocument::Compact` + `canReadLine()` / `readLine()`）** 处理 TCP 拆包与黏包。

### 4.1 协议清单

| `type` | 方向 | 核心字段 | 用途 |
|---|---|---|---|
| `broadcast` | Server → Client | `text` | 全员系统广播推送 |
| `verify_face` | Client → Server | `action`、`image`(Base64 JPEG) | 上班打卡 / 下班打卡 / 门禁刷脸开锁 |
| `verify_ack` | Server → Client | `action`、`ok`、`score`、`threshold`、`empNo`、`name`、`message` | 人脸核验与打卡回执 |
| `apply_submit` | Client → Server | `applyType`、`empNo`、`name`、`payload`、`image`(注册用) | 4 类审批申请统一提交入口 |
| `apply_ack` | Server → Client | `applyType`、`ok`、`applyId`、`message` | 申请提交确认回执 |
| `approval_result` | Server → Client | `applyType`、`applyId`、`approved`、`empNo`、`name`、`message` | 管理员审批通过/驳回后广播通知 |

其中 `apply_submit` 的 `applyType` 与数据库 `approvals.apply_type` 完全一致：
- `"register"`（入职注册）：`payload = { idCard, phone, address }` + `image`
- `"leave"`（请假申请）：`payload = { leaveType, startDate, endDate, reason }`
- `"resign"`（离职申请）：`payload = { leaveDate, reason }`
- `"advance"`（出差备用金）：`payload = { destination, amount, purpose }`

> **协议维护提示**：当前采用直接写字符串 key 的轻量方式（方式 A）；如果后续消息类型继续增多，可抽一个共享头文件 `Demo/common/protocol.h` 集中定义 `inline const QString` 常量，由编译期保证双端字段拼写一致。

### 4.2 服务端核心业务规则
1. **刷脸打卡 & 门禁核验（`verify_face`）**：
   - YuNet 检测最大人脸并对齐裁剪 → SFace 提取 128D 特征（512 字节）→ 与在职员工库算余弦相似度，阈值动态读取 `m_sliderThreshold`（`0.30 ~ 0.60`）。
   - **60 秒防连刷冷却**：用 `QHash<QString, qint64> m_lastVerifyMs` 按 `"工号_动作"` 缓存上次核验毫秒时间戳，60 秒内重复触发直接拦截且不写库。
   - **09:00 迟到判定**：上班打卡超过 `09:00:00` 记 `"迟到"`，否则 `"正常"`；下班打卡更新 `clock_out_time`；门禁开锁仅核验放行不改考勤表。
2. **4 类待办审批（`handleApprovalAction`）**：
   - **入职通过**：提取 `rec.faceImage` 特征 → 写入 `employees` → 更新审批状态 → 刷新特征库计数与考勤表。
   - **请假通过**：按 `startDate ~ endDate` 调用 `recordLeave()` 将区间考勤写为 `"请假"`。
   - **离职通过**：调用 `deactivateEmployee(empNo)` 将 `is_active` 置为 `0`（逻辑停用，此后刷脸不再匹配）。
   - **出差备用金通过**：更新审批状态并推送结果。
   - **防崩溃细节**：表格单元格内“通过/驳回”按钮的槽函数使用 `QTimer::singleShot(0, ...)` 延迟执行刷新，避免在按钮 `clicked` 回调内同步销毁按钮自身。

---

## 5. `QDialog` 与 `QMessageBox` 的区别与配合

继承关系：`QWidget` → `QDialog`（自定义弹窗毛坯房） → `QMessageBox`（官方标准提示弹窗）。

| 对比项 | `QDialog` | `QMessageBox` |
|---|---|---|
| **内容结构** | 完全自由，可放任意布局、输入框、下拉框、日期控件、图片预览 | 固定结构：图标 + 简短文字 + 标准按钮（OK / Yes / No / Cancel） |
| **适用场景** | 表单录入与复杂交互（入职注册、请假、离职、备用金弹窗） | 报错提醒、操作反馈、二次确认 |
| **典型用法** | 栈对象 `QDialog dlg(this);` + `if (dlg.exec() == QDialog::Accepted)` | 一行静态函数 `QMessageBox::warning(this, "提示", "...");` |

核心要点：
- `dlg.exec()` 会模态阻塞当前函数并等待用户关闭弹窗，返回 `QDialog::Accepted` 或 `QDialog::Rejected`；
- 点“确定”时先做必填校验，校验通过再调用 `dlg.accept()` 关窗，未通过则弹 `QMessageBox::warning(&dlg, ...)` 拦住用户继续填写；
- 栈上创建配合 `exec()`，函数结束自动析构，无需担心内存泄漏。

---

## 6. 联调实战排错记录

### 问题 1：提交入职注册时提示“服务端数据库未打开”
- **原因**：`Server::initDB()` 使用了 `applicationDirPath() + "/data/facegate.db"`，但构建目录下尚未创建 `data/` 文件夹。**SQLite 只会在父目录存在时自动新建 `.db` 文件，不会自动建目录**。
- **解决**：在 `DatabaseManager::open(const QString &dbPath)` 打开数据库前自动建目录：
  ```cpp
  const QString dirPath = QFileInfo(dbPath).absolutePath();
  if (!QDir().mkpath(dirPath)) {
      m_lastError = QStringLiteral("无法创建数据库目录: %1").arg(dirPath);
      return false;
  }
  ```

### 问题 2：数据库路径能不能写裸相对路径（如 `"data/facegate.db"`）？
- **不推荐裸相对路径**：它依赖进程当前工作目录（Working Directory），从 Qt Creator、终端或双击启动时路径可能不一致，容易出现“换个方式启动数据就丢了”的假象。
- **两种稳妥方案**：
  - 交付/打包场景：`QCoreApplication::applicationDirPath() + "/data/facegate.db"`（相对可执行文件固定位置）；
  - 开发期防清空 `build/` 丢数据：在 `CMakeLists.txt` 注入 `SERVER_SRC_DIR="${CMAKE_CURRENT_SOURCE_DIR}"`，指向 `SERVER_SRC_DIR + "/db/facegate.db"`。

### 问题 3：员工入职工号跳号（非连续递增）
- **原因**：最初写成了 `QString("EN%1").arg(rec.id, 4, 10, QChar('0'))`，直接复用了 4 类审批共用的 `approvals.id`，中间夹杂请假/离职/备用金或被驳回的申请都会消耗 `id`。
- **区分与解决**：
  - 审批表里的“申请编号”对应全局工单流水号，跳号属于正常现象；
  - 若希望员工工号严格按实际入职顺序线性递增（`EN0001 → EN0002 → EN0003`），改为基于 `employees` 表生成：
    ```cpp
    QString DatabaseManager::nextEmpNo()
    {
        QSqlQuery query(m_database);
        int nextId = 1;
        if (query.exec(QStringLiteral("SELECT COALESCE(MAX(id), 0) + 1 FROM employees"))
            && query.next()) {
            nextId = query.value(0).toInt();
        }
        return QStringLiteral("EN%1").arg(nextId, 4, 10, QChar('0'));
    }
    ```

### 问题 4：`sqlite3` 查询 `SELECT * FROM employees` 出现“乱码、截断与错行”
- **原因**：**不是数据库污染！** `face_feature` 列存的是 128 个 32 位 `float` 组成的 **512 字节原始二进制 BLOB**。终端强行把它当文字打印时：
  - 非 UTF-8 字节显示为乱码 ``；
  - 二进制中含 `0x0A` / `0x0D` / 控制符导致错行、吞字；
  - 前几个字节若刚好含 `0x00`，会触发字符串截断，看起来像字段为空或很短。
- **正确验证方式**：查询时跳过原始 BLOB，改查字节长度是否为 `512`：
  ```sql
  SELECT id, emp_no, name, phone, address,
         length(face_feature) AS feat_bytes,
         is_active, created_at
  FROM employees;
  ```
  > 若终端被二进制控制字符弄花屏，退出 `sqlite3` 后执行 `reset` 即可恢复正常。
