# 01. 系统架构、本地模型方案与分阶段开发指南

## 1. 核心目标与去云端 API 架构

本项目将原有基于 HTTP 阿里云 API 的人脸核验，完全替换为**纯本地离线人脸识别模型**，并实现完整的 **C/S（TCP）人脸识别考勤与门禁系统**：

- **端侧（员工客户端）**：只运行超轻量的 **YuNet 人脸检测（~230 KB）**，负责摄像头采集、实时画检测框与 5 点关键点、前端画质/人数质检，合格后再抓拍发送给服务端。
- **服务端（后台管理主机）**：运行 **YuNet 对齐 + SFace 128 维特征提取（~37 MB）+ 内存 1:N 余弦相似度匹配**，统一完成考勤/门禁裁决、审批流转、SQLite 持久化与全员公告广播。

> 为什么识别比对放在服务端？
> 1. **防篡改**：客户端无法伪造“识别通过”结果，考勤记录与门禁放行完全由服务端裁决。
> 2. **多终端一致**：入职审批通过或离职停用时，服务端更新特征库后所有在线客户端立即生效，无需下发员工隐私底库。

---

## 2. 本地人脸模型选型与核心流水线

### 2.1 首选方案（推荐）：OpenCV 4.8+ 原生 DNN（YuNet + SFace）

- **零 Python 依赖、纯 C++ 原生类**，非常适合 Qt6 + CMake 工程。
- 所需开源模型文件（OpenCV Zoo，完全免费离线运行）：
  - 人脸检测：`face_detection_yunet_2023mar.onnx`（约 230 KB）
  - 人脸识别：`face_recognition_sface_2021dec.onnx`（约 37 MB）
- 核心调用流程：
  1. `detector->detect(frame, faces)`：检测人脸框与 5 个关键点（双眼、鼻尖、嘴角）。
  2. `recognizer->alignCrop(frame, faces.row(0), alignedFace)`：基于 5 关键点做仿射对齐裁剪。
  3. `recognizer->feature(alignedFace, feat)`：输出 128 维 `CV_32F` 特征向量（512 字节）。
  4. `recognizer->match(feat1, feat2, cv::FaceRecognizerSF::DisType::FR_COSINE)`：计算余弦相似度。
- **阈值建议**：OpenCV 官方推荐同一人阈值 `>= 0.363`；实际考勤与门禁建议默认设为 **`0.40`（可在服务端界面微调 `0.35 ~ 0.50`）**。
- **线程安全注意**：`cv::FaceDetectorYN` 与 `cv::FaceRecognizerSF` 实例不可跨线程并发共享；服务端工作线程应使用 `thread_local` 实例或互斥锁队列串行推理。

### 2.2 进阶可选方案（二期升级）

在保留统一 `FaceEngine` 接口的前提下，后续可将底层替换为 **ONNX Runtime C++ + SCRFD（检测）+ ArcFace (`w600k_mbf.onnx` / `w600k_r50.onnx`，512 维特征)**，提升戴眼镜、逆光及大角度侧脸识别鲁棒性。

---

## 3. 建议的工程目录结构（正式编码时参考）

```text
QT_Project_Facial_Recognition/
├── design_toolkit/        # 本设计文档与 UI 原型工具包
├── models/                # 存放 yunet 与 sface 的 .onnx 权重文件
├── common/                # 共享静态库：PacketCodec(TCP封包)、Protocol枚举、FaceEngine封装
├── server/                # 后台服务端：QTcpServer、QThreadPool推理、SQLite DAO、审批/日历/广播UI
└── client/                # 员工客户端：CameraWorker、YuNet前端预检、QTcpSocket、主界面与4个弹窗
```

---

## 4. TCP 自定义二进制通信协议（防粘包 / 拆包）

由于业务中包含 100 KB ~ 500 KB 的人脸 JPG 图像数据，必须采用**定长包头 + 变长载荷**的二进制帧格式：

| 字段 | 字节数 | 类型 | 说明 |
| :--- | :---: | :--- | :--- |
| `Magic` | 4 B | `uint32_t` (Big-Endian) | 固定魔数 `0x46414345` (`"FACE"`)，用于帧同步与校验 |
| `Version` | 1 B | `uint8_t` | 协议版本，默认 `1` |
| `MsgType` | 2 B | `uint16_t` (Big-Endian) | 消息类型枚举（见下表） |
| `PayloadLen` | 4 B | `uint32_t` (Big-Endian) | 后续 UTF-8 JSON（或 JSON+二进制）长度，限制上限如 10 MB |
| `Payload` | N B | `QByteArray` | 业务数据体（推荐 JSON，图片字段可用 Base64 或二次长度前缀附加） |

### 核心消息类型 (`MsgType`)

| 编码 | 枚举名 | 方向 | 说明 |
| :--- | :--- | :---: | :--- |
| `0x0001` | `MSG_HEARTBEAT` | 双向 | 心跳包，检测断线重连 |
| `0x0101` | `MSG_FACE_CLOCK_IN_REQ` | C → S | 上班刷脸打卡请求（含人脸 JPG） |
| `0x0102` | `MSG_FACE_CLOCK_OUT_REQ` | C → S | 下班刷脸打卡请求（含人脸 JPG） |
| `0x0103` | `MSG_FACE_GATE_VERIFY_REQ` | C → S | 门禁刷脸核验请求（含人脸 JPG） |
| `0x0180` | `MSG_FACE_VERIFY_RESP` | S → C | 识别裁决响应（成功/失败、工号、姓名、余弦分数、状态文案） |
| `0x0201` | `MSG_APPLY_REGISTER_REQ` | C → S | 入职员工信息录入申请（人脸图 + 姓名/身份证/电话/住址） |
| `0x0202` | `MSG_APPLY_LEAVE_REQ` | C → S | 请假申请（工号/姓名/类型/起止日期/事由） |
| `0x0203` | `MSG_APPLY_RESIGN_REQ` | C → S | 离职申请（工号/姓名/预计离职日/原因） |
| `0x0204` | `MSG_APPLY_ADVANCE_REQ` | C → S | 出差备用金申请（工号/姓名/目的地/天数/金额/用途） |
| `0x0280` | `MSG_APPLY_SUBMIT_RESP` | S → C | 申请提交回执（申请单号、已受理/校验失败原因） |
| `0x0301` | `MSG_SERVER_BROADCAST` | S → All C | 服务端主动向全部在线客户端广播通知 |

---

## 5. SQLite 数据库建表 SQL（服务端使用）

```sql
-- 1. 员工主档案表（含 128 维人脸特征向量 BLOB）
CREATE TABLE IF NOT EXISTS employees (
    emp_id          TEXT PRIMARY KEY,          -- 工号，如 E1001
    name            TEXT NOT NULL,
    id_card         TEXT NOT NULL UNIQUE,      -- 18 位身份证号
    phone           TEXT NOT NULL,
    address         TEXT NOT NULL,
    face_img_path   TEXT NOT NULL,             -- 本地归档人脸图片路径
    face_embedding  BLOB NOT NULL,             -- 128 * sizeof(float) = 512 字节
    status          TEXT NOT NULL DEFAULT 'ACTIVE', -- ACTIVE / RESIGNED
    created_at      TEXT NOT NULL
);

-- 2. 每日考勤记录表
CREATE TABLE IF NOT EXISTS attendance_records (
    id              INTEGER PRIMARY KEY AUTOINCREMENT,
    emp_id          TEXT NOT NULL,
    work_date       TEXT NOT NULL,             -- 格式 YYYY-MM-DD
    clock_in_time   TEXT,                      -- 格式 HH:MM:SS
    clock_out_time  TEXT,                      -- 格式 HH:MM:SS
    status          TEXT NOT NULL,             -- NORMAL / LATE / EARLY_LEAVE / LEAVE / ABSENT
    similarity      REAL DEFAULT 0.0,
    UNIQUE(emp_id, work_date),
    FOREIGN KEY(emp_id) REFERENCES employees(emp_id)
);

-- 3. 审批申请表（入职 / 请假 / 离职 / 出差备用金）
CREATE TABLE IF NOT EXISTS approval_requests (
    id              INTEGER PRIMARY KEY AUTOINCREMENT,
    req_type        TEXT NOT NULL,             -- REGISTER / LEAVE / RESIGN / ADVANCE
    emp_id          TEXT,                      -- 入职申请审批前为空
    applicant_name  TEXT NOT NULL,
    payload_json    TEXT NOT NULL,             -- 各类型申请结构化详情 JSON
    face_img_path   TEXT,                      -- 入职申请提交的人脸原图路径
    review_status   TEXT NOT NULL DEFAULT 'PENDING', -- PENDING / APPROVED / REJECTED
    review_note     TEXT,
    created_at      TEXT NOT NULL,
    reviewed_at     TEXT
);

-- 4. 管理员公告广播历史表
CREATE TABLE IF NOT EXISTS broadcast_logs (
    id              INTEGER PRIMARY KEY AUTOINCREMENT,
    content         TEXT NOT NULL,
    created_at      TEXT NOT NULL
);
```

---

## 6. 分阶段开发实施路线图

| 阶段 | 阶段名称 | 你要做的具体任务 | 阶段里程碑输出 |
| :---: | :--- | :--- | :--- |
| **Phase 0** | 环境与模型验证 | 安装 `libopencv-dev` (≥ 4.8) 与 Qt6 (`Widgets/Network/Sql`)；下载 `YuNet` + `SFace` ONNX 模型；写 30 行测试 Demo 跑通两张照片的余弦相似度计算 | 命令行输出同人分数 ≥ 0.40、异人分数 < 0.25 |
| **Phase 1** | 公共协议与编解码 | 实现 `common/PacketCodec` 与 `Protocol` 枚举，写单元测试模拟“单包拆成 3 段到达”和“2 个包粘在一起到达” | 拆粘包单元测试 100% 通过 |
| **Phase 2** | 本地人脸引擎封装 | 实现 `common/FaceEngine`（检测、质量过滤、对齐提特征、1:N 匹配） | 独立测试库可加载 5 张人脸并完成毫秒级 1:N 检索 |
| **Phase 3** | 服务端核心与持久化 | 搭建 SQLite DAO + `QTcpServer` 连接管理 + `QThreadPool` 异步推理 + 4 类审批闭环 + `QCalendarWidget` 联动考勤表 + 广播 | 服务端独立启动、建库、加载特征库并支持模拟客户端联调 |
| **Phase 4** | 客户端采集与业务 UI | 搭建摄像头采集线程（建议附带本地图/视频模拟模式）+ YuNet 实时画框 + 打卡/门禁按钮 + 4 个 `QDialog` 弹窗 + 断线重连与广播接收 | 客户端能完整走通注册、打卡、门禁、请假/离职/备用金 |
| **Phase 5** | 联调与边界打磨 | 多客户端并发测试、防连刷冷却（60s）、迟到/早退判定、离职即时吊销门禁、断网重连与服务端重启恢复 | 按 `03_acceptance_checklist.md` 逐项勾选验收 |
