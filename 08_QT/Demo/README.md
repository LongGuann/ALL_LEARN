# FaceGate — 基于 Qt 6 与 OpenCV 的员工考勤与门禁系统（Demo）

FaceGate 是一套采用 **Client / Server 架构** 的桌面端人脸考勤与门禁演示系统，基于 **Qt 6（C++）**、**SQLite 3** 与 **OpenCV（YuNet + SFace 128D）** 实现，涵盖实时摄像头预览与抓拍、长连接 JSON 通信、本地深度学习人脸比对、考勤规则判定以及员工自助申请审批闭环。

---

## 一、核心功能

### 客户端（`Client` — 员工考勤与门禁终端）
- **实时视频与按需抓拍**：基于 `QtMultimedia`（`QCamera` + `QMediaCaptureSession` + `QVideoSink`）调用系统默认摄像头（优先匹配 `640×480`），实时渲染预览，并在打卡或注册时将最新帧压缩为 JPEG 字节流上传。
- **考勤 / 门禁双模式切换**：通过互斥 `QButtonGroup` 在「考勤模式（上班打卡 / 下班打卡）」与「门禁模式（门禁刷脸开锁）」之间切换，联动标题提示与按钮可用状态。
- **员工自助业务弹窗**：内置 4 类模态 `QDialog` 表单，支持基础必填校验与提交回执：
  - **录入员工信息（入职注册）**：自动抓拍当前人脸并支持弹窗内预览与重新抓拍；
  - **请假申请**：支持事假 / 病假 / 年假与起止日期校验；
  - **离职申请**：提交预计离职日与说明；
  - **出差备用金申请**：提交出差地点、金额与用途。
- **TCP 长连接与状态回执**：默认连接 `127.0.0.1:9000`，断线后每 3 秒自动重连；顶部实时电子时钟、系统广播条与带时间戳、错误标红、200 条上限的本机回执日志列表。

### 服务端（`Server` — 人脸考勤后台管理服务器）
- **本地人脸检测与识别（YuNet + SFace）**：解码客户端上传的 JPEG 图像，使用 OpenCV `FaceDetectorYN` 检测画面中面积最大的人脸与 5 个关键点，经 `FaceRecognizerSF` 对齐裁剪并提取 128 维浮点特征（512 字节），与在职员工库计算余弦相似度。
- **可调参数与考勤业务规则**：
  - 滑块实时调节 SFace 余弦相似度阈值（`0.30 ~ 0.60`，默认 `0.40`）；
  - 按 `工号 + 动作` 执行 **60 秒防连刷冷却**；
  - 上班打卡超过 **`09:00:00`** 自动标记为「迟到」，否则为「正常」；下班打卡更新签退时间；门禁开锁仅校验放行不改动考勤表。
- **待办审批队列**：分页展示入职注册、请假、离职、出差备用金 4 类待审批记录，支持一键「通过 / 驳回」：
  - 入职通过：提取 128D 特征、分配连续工号（`EN0001` 起）写入员工库；
  - 请假通过：按起止日期批量写入当日考勤状态为「请假」；
  - 离职通过：逻辑停用员工（`is_active = 0`），刷脸不再放行；
  - 审批完成后向在线终端广播审批结果回执。
- **考勤日历与员工明细**：基于 SQLite 持久化存储，点击日历任意日期即可通过 `LEFT JOIN` 查看在职员工当日考勤状态（正常 / 迟到 / 请假 / 缺勤）与人数统计。
- **全员广播通知**：一键向全部在线 TCP 终端推送通知并持久化记录广播历史。

---

## 二、目录结构

```text
Demo/
├── README.md                               # 项目说明文档
├── Client/                                 # 员工考勤与门禁终端
│   ├── CMakeLists.txt                      # 依赖 Qt6::Core / Widgets / Multimedia / Network
│   ├── main.cpp
│   ├── client.h / client.cpp / client.ui   # 纯代码分区布局、模式切换、业务弹窗与信号衔接
│   ├── camera/
│   │   ├── camera_worker.h                 # 默认摄像头采集、最新帧缓存与 JPEG 编码
│   │   └── camera_worker.cpp
│   └── network/
│       ├── tcp_client.h                    # QTcpSocket、3 秒断线重连、按 '\n' 拆包 JSON 收发
│       └── tcp_client.cpp
├── Server/                                 # 人脸考勤后台管理服务器
│   ├── CMakeLists.txt                      # 依赖 Qt6::Core / Widgets / Network / Sql + OpenCV
│   ├── main.cpp
│   ├── server.h / server.cpp / server.ui   # 审批队列、全员广播、阈值滑块、考勤日历与明细
│   ├── network/
│   │   ├── tcp_server.h                    # QTcpServer 多客户端管理、单发与广播
│   │   └── tcp_server.cpp
│   ├── db/
│   │   ├── database_manager.h              # SQLite 命名连接、WAL/外键配置、4 张表与 CRUD 封装
│   │   └── database_manager.cpp
│   ├── face/
│   │   ├── face_engine.h                   # OpenCV YuNet 检测 + SFace 128D 特征提取与余弦比对
│   │   └── face_engine.cpp
│   └── models/                             # ONNX 模型目录（编译后自动复制到可执行文件旁）
│       ├── face_detection_yunet_2023mar.onnx
│       └── face_recognition_sface_2021dec.onnx
└── note/                                   # 阶段开发笔记与联调排错记录
    ├── FaceGate_开发与排错笔记.md
    ├── FaceGate_开发笔记.md
    ├── 摄像头与TCP通信开发笔记.md
    ├── Client开发笔记_摄像头与模式联动.md
    └── 客户端摄像头与开发笔记.md
```

---

## 三、环境要求与模型准备

### 1. 编译环境
- **编译器**：支持 C++17 的 GCC / Clang / MSVC
- **构建工具**：CMake >= 3.19（推荐配合 Ninja 或 Qt Creator）
- **Qt 版本**：Qt 6.5+（已于 Qt 6.12.1 环境验证），需安装以下模块：
  - 客户端：`Core`、`Widgets`、`Multimedia`、`Network`
  - 服务端：`Core`、`Widgets`、`Network`、`Sql`
- **OpenCV**：OpenCV 4.5.4+（需包含 `opencv_objdetect` 模块中的 `FaceDetectorYN` 与 `FaceRecognizerSF`）

### 2. 人脸模型文件
服务端依赖 OpenCV Zoo 提供的两个轻量 ONNX 模型（因模型文件较大，未随 Git 仓库提交）。请下载后放入 `Demo/Server/models/` 目录：

- `face_detection_yunet_2023mar.onnx`（YuNet 人脸检测，约 228 KB）
- `face_recognition_sface_2021dec.onnx`（SFace 128D 人脸识别，约 37 MB）

`Server/CMakeLists.txt` 已配置 `POST_BUILD` 钩子，构建完成后会自动将 `models/` 目录复制到可执行文件同级目录。

---

## 四、编译与运行

### 方式一：Qt Creator 打开（推荐）
1. 在 Qt Creator 中分别打开 `Demo/Server/CMakeLists.txt` 和 `Demo/Client/CMakeLists.txt`。
2. 选择本机 Qt 6 Kit 完成配置并构建。
3. **先运行 `Server`**（默认监听 `:9000`，首次启动会在可执行文件同级 `db/facegate.db` 自动建库建表），**再运行 `Client`**（自动连接 `127.0.0.1:9000`）。

### 方式二：命令行构建

```bash
# 1. 构建服务端
cmake -S Demo/Server -B Demo/Server/build -DCMAKE_BUILD_TYPE=Release
cmake --build Demo/Server/build --parallel

# 2. 构建客户端
cmake -S Demo/Client -B Demo/Client/build -DCMAKE_BUILD_TYPE=Release
cmake --build Demo/Client/build --parallel

# 3. 启动（先启服务端，再启客户端）
./Demo/Server/build/Server &
./Demo/Client/build/Client
```

### 快速体验流程
1. 在 `Client` 点击 **「录入员工信息（入职注册）」**，填写姓名并确认抓拍人脸后提交；
2. 切换到 `Server` 的 **「待办审批队列 → 入职注册」** 标签页，点击 **「通过」**，右上角特征库人数随即 `+1`；
3. 回到 `Client` 面向摄像头点击 **「上班打卡」**、**「下班打卡」** 或切换门禁模式点击 **「门禁刷脸开锁」**，即可查看实时余弦相似度得分与考勤明细联动更新。

---

## 五、双端 TCP 通信协议速查

双端基于长连接 TCP（端口 `9000`）传输 **紧凑单行 JSON + 换行符 `\n`（`QJsonDocument::Compact`）**，接收端使用 `QTcpSocket::canReadLine()` / `readLine()` 处理 TCP 拆包与黏包；图片统一先压缩为 JPEG 再经 Base64 编码写入 `image` 字段。

| `type` | 方向 | 关键字段 | 用途 |
| :--- | :--- | :--- | :--- |
| `broadcast` | Server → Client | `text` | 全员系统广播推送 |
| `verify_face` | Client → Server | `action`、`image`（Base64 JPEG） | 上班打卡 / 下班打卡 / 门禁刷脸开锁 |
| `verify_ack` | Server → Client | `action`、`ok`、`score`、`threshold`、`empNo`、`name`、`message` | 人脸识别与考勤回执 |
| `apply_submit` | Client → Server | `applyType`、`empNo`、`name`、`payload`、`image`（注册必填） | 4 类审批申请统一提交 |
| `apply_ack` | Server → Client | `applyType`、`ok`、`applyId`、`message` | 申请提交确认回执 |
| `approval_result` | Server → Client | `applyType`、`applyId`、`approved`、`empNo`、`name`、`message` | 管理员审批通过/驳回广播 |

`apply_submit` 的 `applyType` 取值说明：
- `"register"`：`payload = { idCard, phone, address }` + `image`
- `"leave"`：`payload = { leaveType, startDate, endDate, reason }`
- `"resign"`：`payload = { leaveDate, reason }`
- `"advance"`：`payload = { destination, amount, purpose }`

---

## 六、SQLite 数据库表结构

服务端启动时自动启用 `PRAGMA foreign_keys = ON;` 与 `PRAGMA journal_mode = WAL;`，并初始化 4 张表：

| 表名 | 核心字段 | 作用说明 |
| :--- | :--- | :--- |
| `employees` | `id`, `emp_no (UNIQUE)`, `name`, `id_card`, `phone`, `address`, `face_feature (BLOB)`, `is_active`, `created_at` | 在职与离职员工档案及 128 维浮点特征（512 字节） |
| `attendance_records` | `id`, `emp_no`, `work_date`, `clock_in_time`, `clock_out_time`, `status`, `similarity`, `UNIQUE(emp_no, work_date)` | 每日打卡与请假记录，按 `(emp_no, work_date)` 执行 Upsert |
| `approvals` | `id`, `apply_type`, `emp_no`, `name`, `payload_json`, `face_image (BLOB)`, `status`, `created_at` | 4 类待办审批申请队列与状态流转 |
| `broadcast_logs` | `id`, `content`, `sent_count`, `created_at` | 全员广播历史持久化 |

---

## 七、常见排错提示

1. **数据库打开失败 / 目录不存在**：SQLite 不会自动创建缺失的父目录，`DatabaseManager::open()` 内部已通过 `QDir().mkpath(...)` 自动补建父目录。
2. **`sqlite3` 命令行查询 `employees` 出现乱码或错行**：属于正常现象，因为 `face_feature` 列存的是 512 字节原始二进制浮点数组，请避免 `SELECT *`，改用 `length(face_feature)` 验证特征字节数：
   ```sql
   SELECT id, emp_no, name, length(face_feature) AS feat_bytes, is_active FROM employees;
   ```
3. **模型加载失败**：确认 `Demo/Server/models/` 下已放入 `face_detection_yunet_2023mar.onnx` 与 `face_recognition_sface_2021dec.onnx` 并重新触发构建，使其同步到构建输出目录的 `models/` 下。
4. **更多细节**：完整的架构推演、Qt 6 信号槽避坑与联调排错过程见 [note/FaceGate_开发与排错笔记.md](note/FaceGate_开发与排错笔记.md)。
