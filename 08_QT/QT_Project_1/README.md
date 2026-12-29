# FaceAttendanceSystem（Qt6 + OpenCV 人脸识别员工打卡系统）

一个基于 **C/S 边云协同架构（方案 A）** 的桌面级人脸识别考勤系统练习工程。  
采用 **Qt 6 (Widgets / Network / Sql)** + **OpenCV 4 (YuNet + SFace)** + **SQLite** 构建，参考企业级 C++ 桌面/嵌入式视觉项目进行分层与模块化组织。

---

## 1. 系统架构与核心分工（方案 A：端侧检测 + 中心识别）

```text
┌──────────────────────────────┐            TCP 自定义定长帧协议            ┌──────────────────────────────────┐
│   AttendanceClient (打卡终端) │  ──────────────────────────────────────>  │   AttendanceServer (管理与识别端)  │
│                              │   [Magic][Ver][Type][Len][JSON+JPG]       │                                  │
│  1. CameraWorker (独立线程)   │                                           │  1. TcpServer (多终端连接管理)     │
│     - OpenCV VideoCapture    │                                           │  2. FaceEngine (OpenCV SFace)    │
│     - YuNet 人脸检测+5关键点  │                                           │     - alignCrop 人脸对齐          │
│     - 稳定帧过滤 & JPEG 压缩  │  <──────────────────────────────────────  │     - 128维特征提取 & 余弦比对     │
│  2. TcpClient (心跳/断线重连) │       RecognizeResp (工号/姓名/相似度)      │  3. DatabaseManager (SQLite)     │
│  3. ClientWindow (实时预览)   │                                           │     - 员工与特征库管理            │
└──────────────────────────────┘                                           │     - 考勤日志入库与查询导出     │
                                                                           └──────────────────────────────────┘
```

### 为什么采用方案 A？
- **省带宽**：客户端只在检测到清晰、正对的人脸后才打包发送 JPEG 图像与关键点坐标，而不是把 30 FPS 原始视频流不断推给服务端。
- **易扩展与安全**：员工生物特征库（128 维向量）和 SQLite 数据库集中在服务端，多台打卡终端只需接入同一个服务端即可共享人员库，无需向每台终端下发敏感人脸数据。
- **低门槛高性能**：`YuNet`（约 230 KB）在普通 CPU 上即可流畅跑 30 FPS；`SFace` 在服务端按需触发，单次推理仅几十毫秒。

---

## 2. 工程目录结构

> 注：顶层 CMake 工程名为 `FaceAttendanceSystem`（若原工作文件夹叫 `QT_Project_1`，可随时按需重命名外层文件夹为 `FaceAttendanceSystem`）。

```text
FaceAttendanceSystem/
├── CMakeLists.txt                     # 顶层聚合工程（统一 C++17、Qt6、OpenCV、输出目录与资源同步）
├── .gitignore
├── README.md
├── Common/                            # 共享静态库 AttendanceCommon（消除两端协议重复定义）
│   ├── CMakeLists.txt
│   ├── include/common/
│   │   ├── app_config.h               # 默认端口、协议魔数、YuNet/SFace 阈值、防抖冷却时间
│   │   ├── types.h                    # FaceDetection / EmployeeInfo / AttendanceRecord / RecognizeResult
│   │   └── protocol.h                 # 自定义 TCP 帧协议接口（自动解决粘包/半包）
│   └── src/
│       └── protocol.cpp
├── Client/                            # 打卡终端可执行程序 AttendanceClient
│   ├── CMakeLists.txt
│   ├── main.cpp
│   ├── ui/                            # 界面层：ClientWindow（只负责展示和信号连接）
│   ├── camera/                        # 采集与视觉层：CameraWorker（运行在独立 QThread）
│   ├── network/                       # 通信层：TcpClient（连接、心跳、自动重连、拆包）
│   └── resources/                     # 静态资源：client.qrc（图标、QSS、提示音）
├── Server/                            # 服务端与后台管理程序 AttendanceServer
│   ├── CMakeLists.txt
│   ├── main.cpp
│   ├── ui/                            # 管理界面：日志监控 / 员工人脸录入 / 考勤查询导出
│   ├── network/                       # 通信层：TcpServer（多客户端管理、请求分发）
│   ├── face/                          # 算法引擎层：FaceEngine（SFace 对齐、特征提取、余弦比对）
│   ├── db/                            # 数据访问层：DatabaseManager（SQLite WAL 模式、CRUD）
│   └── resources/                     # 服务端资源：server.qrc
└── assets/                            # 外部非代码资源（构建时自动同步至 build/assets/）
    ├── models/                        # 放置 YuNet 与 SFace 的 .onnx 模型文件
    └── sql/
        └── schema.sql                 # SQLite 建表脚本（employees + attendance_logs）
```

---

## 3. 企业级项目框架设计原则（本工程的落地方式）

在企业中开发此类 C++ / Qt 视觉项目，通常遵循以下 **5 条核心架构原则**：

1. **关注点分离（Layered Architecture）**：
   - `ui/` 只管界面渲染与用户交互，**严禁在 UI 类里直接写 SQL、Socket 字节解析或 OpenCV 推理**。
   - 视觉算法（`camera/`、`face/`）、网络通信（`network/`）、数据库持久化（`db/`）各自独立封装，通过接口或 Qt 信号槽通信。
2. **共享契约独立成库（`Common`）**：
   - 通信协议、消息类型、数据结构抽成 `AttendanceCommon` 静态库，保证 Client 和 Server 编译期类型一致，修改一处两端同步生效。
3. **严格的线程隔离**：
   - Qt 主线程只跑 UI 事件循环。
   - 客户端摄像头采集 + YuNet 检测放在独立 `QThread`（采用 `moveToThread` 模式，而非继承 `QThread` 重写 `run`）。
   - 服务端 SFace 特征比对在进阶阶段放入 `QThreadPool` / 工作线程，避免阻塞网络收发和后台管理界面。
4. **TCP 显式成帧协议（防粘包/半包）**：
   - TCP 是字节流不是消息流。本工程采用 `12 字节固定大端帧头（Magic + Version + MsgType + PayloadLen）+ 负载` 解决粘包与半包问题。
5. **代码、资源、运行期数据分离**：
   - 源码在 `Client/Server/Common`，只读模型与 SQL 在 `assets/`，运行期生成的 `attendance.db` 和日志统一落在运行目录的 `data/` 下且不提交到 Git。

---

## 4. 环境要求与构建运行

### 4.1 依赖环境
- **Qt 6.5+**（包含组件：`Core`、`Widgets`、`Network`、`Sql`）
- **OpenCV 4.5.4+**（需包含 `objdetect` 模块以支持 `cv::FaceDetectorYN` 与 `cv::FaceRecognizerSF`）
- **CMake 3.19+** & **C++17 编译器**（GCC / Clang / MSVC）

### 4.2 放置模型文件
将你已下载的模型放入 `assets/models/`：
- `assets/models/face_detection_yunet_2023mar.onnx`
- `assets/models/face_recognition_sface_2021dec.onnx`

### 4.3 编译构建

**方式一：Qt Creator 打开（推荐）**
1. 直接用 Qt Creator 打开根目录的 `CMakeLists.txt`。
2. 选择 Desktop Qt 6 Kit 完成 Configure 与 Build。
3. 在左下角运行配置中可分别启动 `AttendanceServer` 和 `AttendanceClient`。

**方式二：命令行构建（Linux）**
```bash
cmake -S . -B build -G Ninja -DCMAKE_PREFIX_PATH=/home/longguan/Qt/6.12.1/gcc_64
cmake --build build
```

构建完成后，可执行文件位于：
- `build/bin/AttendanceServer`
- `build/bin/AttendanceClient`
- 同步后的模型与 SQL 位于 `build/assets/`

---

## 5. 推荐开发路线图（Milestone 驱动，先跑通闭环再叠加功能）

第一次做综合项目，切忌一上来把所有界面和复杂功能同时写完。建议严格按照以下 **6 个里程碑** 垂直推进，每完成一步都可编译、可演示：

| 阶段 | 目标 | 涉及模块 | 验收标准 |
| :--- | :--- | :--- | :--- |
| **Milestone 1** | **端侧摄像头 + YuNet 实时检测** | `Client/camera`、`Client/ui` | 打开终端窗口能流畅预览摄像头，并在人脸上实时画出绿色检测框与 5 个关键点。 |
| **Milestone 2** | **C/S 网络联通与心跳保活** | `Common/protocol`、`Client/network`、`Server/network` | 先启 Server 再启 Client，Server 日志显示终端接入，断开重启 Server 后 Client 能自动重连。 |
| **Milestone 3** | **端到端人脸识别打卡闭环** | `Server/face`、`Server/db`、`Server/network`、`Client/ui` | 预插 1 条测试员工特征，Client 刷脸发送 JPEG+关键点，Server 提取 SFace 特征比对通过后写库，Client 弹出“打卡成功：姓名+相似度”。 |
| **Milestone 4** | **服务端员工录入与人脸建库** | `Server/ui`、`Server/db`、`Server/face` | 在服务端“员工管理”页支持录入工号/姓名/部门，通过选照片或摄像头抓拍自动提取 128 维特征存入 SQLite，并刷新内存特征缓存。 |
| **Milestone 5** | **考勤查询、防抖与导出** | `Server/ui`、`Server/db` | 加入同一员工 10 秒防重复打卡冷却；支持按日期/姓名筛选考勤记录并导出为 CSV 报表。 |
| **Milestone 6** | **工程化打磨与体验优化** | 全部模块 | 服务端识别迁入线程池、美化 QSS 界面、增加打卡语音提示（`Qt::Multimedia`）、外部配置文件（`QSettings`/JSON）支持。 |

---

## 6. 关键技术注意点（避坑指南）
- **SFace 相似度阈值**：`cv::FaceRecognizerSF::FR_COSINE` 返回余弦相似度，**越大越相似**，OpenCV 官方推荐阈值为 `0.363`（可根据实际光照环境在 `0.36 ~ 0.45` 微调）。
- **YuNet 输入尺寸**：每帧尺寸若变化需调用 `m_detector->setInputSize(frame.size())`，否则会抛出维度不匹配异常。
- **SQLite 线程安全**：`QSqlDatabase` 连接对象**不能跨线程共享**。若服务端后续用线程池做识别，特征比对可在工作线程读内存缓存完成，写考勤记录通过信号槽回到数据库所在线程执行（或每个线程独立建连接）。
