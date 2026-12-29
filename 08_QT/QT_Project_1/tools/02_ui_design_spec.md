# 02. 客户端与服务端 UI 设计规范（Qt6）

可配合打开交互式视觉原型 [ui/face_attendance_ui_prototype.html](./ui/face_attendance_ui_prototype.html) 对照查看，并开启原型右上角的 **「显示 Qt 控件标注」** 开关。

---

## 1. 员工客户端界面 (`ClientMainWindow : QMainWindow`)

### 1.1 整体布局结构

建议主窗口默认尺寸 `1080 × 700`（支持自适应缩放，主布局采用 `QVBoxLayout` + 中部 `QHBoxLayout` 7:5 分栏）：

```text
ClientMainWindow (QMainWindow)
├── 顶部状态栏 (QFrame + QHBoxLayout)
│   ├── 窗口标题与终端编号 (QLabel)
│   ├── TCP 连接状态灯与服务端地址 (QLabel: lblConnStatus)
│   ├── 模式切换：考勤模式 / 门禁模式 (QButtonGroup + QPushButton)
│   └── 实时电子时钟 (QLabel: lblClock, QTimer 1s 刷新)
├── 系统公告条 (QFrame + QHBoxLayout)
│   ├── 标签「系统广播」(QLabel)
│   └── 广播内容显示区 (QLabel: lblBroadcast，收到 MSG_SERVER_BROADCAST 即时更新)
└── 主工作区 (QHBoxLayout，左右比例约 7 : 5)
    ├── 左侧：摄像头与刷脸操作区 (QVBoxLayout)
    │   ├── 摄像头实时预览窗 (QLabel: lblCameraPreview，固定比例 4:3，绘制 YuNet 检测框与 5 关键点)
    │   ├── 识别结果反馈条 (QFrame: frmRecResult，显示状态徽章 + 姓名/工号 + Cosine 相似度分数)
    │   └── 核心操作按钮栏 (QHBoxLayout)
    │       ├── 上班打卡 (QPushButton: btnClockIn，主色高亮)
    │       ├── 下班打卡 (QPushButton: btnClockOut)
    │       └── 门禁刷脸开锁 (QPushButton: btnGateVerify)
    └── 右侧：员工自助业务与本机回执 (QVBoxLayout)
        ├── 员工自助业务区 (QGroupBox + QVBoxLayout)
        │   ├── 录入员工信息 / 入职注册 (QPushButton: btnRegister，突出边框)
        │   ├── 请假申请 (QPushButton: btnLeave)
        │   ├── 离职申请 (QPushButton: btnResign)
        │   └── 出差备用金申请 (QPushButton: btnAdvance)
        └── 本机操作回执流水 (QGroupBox + QListWidget: listLocalLogs)
```

### 1.2 客户端 4 个业务对话框 (`QDialog`) 规范

所有业务弹窗均以模态方式 (`exec()`) 打开，点击提交前必须先完成前端表单校验：

1. **录入员工信息弹窗 (`RegisterDialog`)**
   - 左侧人像采集区：`QLabel` 人脸预览（建议 `224×224`）+ `从摄像头抓拍` 按钮 + `选择本地照片` 按钮 + 本地 YuNet 质检状态标签（必须检测出**有且仅有 1 张清晰正脸**才允许提交）。
   - 右侧 `QFormLayout` 表单：
     - `姓名`（非空，2~20 字符）
     - `身份证号码`（18 位身份证正则校验）
     - `联系电话`（11 位手机号正则校验）
     - `家庭住址`（非空）
   - 底部按钮：`取消` / `提交入职审核`（打包人脸 JPG 与表单发往服务端）。
2. **请假申请弹窗 (`LeaveDialog`)**
   - 字段：工号（`QLineEdit`）、姓名（`QLineEdit`）、请假类型（`QComboBox`：事假/病假/年假/调休）、开始日期与结束日期（`QDateEdit`，校验结束 ≥ 开始）、请假事由（`QPlainTextEdit`）。
3. **离职申请弹窗 (`ResignDialog`)**
   - 字段：工号、姓名、预计最后工作日（`QDateEdit`）、离职原因与交接说明（`QPlainTextEdit`）。
4. **出差备用金申请弹窗 (`AdvanceDialog`)**
   - 字段：工号、姓名、出差目的地（`QLineEdit`）、出差天数（`QSpinBox`）、申请金额（`QDoubleSpinBox`，单位元，> 0）、用途说明（`QPlainTextEdit`）。

---

## 2. 后台服务端界面 (`ServerMainWindow : QMainWindow`)

### 2.1 整体布局结构

建议主窗口默认尺寸 `1280 × 800`（主布局采用 `QVBoxLayout`，上下两部分可用 `QSplitter(Qt::Vertical)` 允许管理员拖动调整高度）：

```text
ServerMainWindow (QMainWindow)
├── 顶部监控状态栏 (QFrame + QHBoxLayout)
│   ├── TCP 监听状态与在线终端数量 (QLabel: lblServerStatus)
│   ├── 本地模型加载状态 (QLabel: YuNet + SFace 128D Ready)
│   └── 当前内存特征库有效人数 (QLabel: lblGalleryCount)
├── 上半区：审批中心与全员广播 (QHBoxLayout，左右比例约 8 : 4)
│   ├── 左侧：待办审批队列 (QGroupBox + QTabWidget: tabApprovals)
│   │   ├── Tab 1: 入职注册申请（带待审数量角标；含人脸缩略图预览 + 姓名/身份证/电话/住址 + 「批准并提取特征入库」/「驳回」）
│   │   ├── Tab 2: 请假申请（工号/姓名/类型/日期范围/事由 + 「批准」/「驳回」）
│   │   ├── Tab 3: 离职申请（工号/姓名/离职日期/原因 + 「批准并停用门禁」/「驳回」）
│   │   └── Tab 4: 出差备用金申请（工号/姓名/目的地/金额/事由 + 「批准」/「驳回」）
│   └── 右侧：广播通知与模型参数 (QVBoxLayout)
│       ├── 全员广播面板 (QGroupBox)
│       │   ├── 公告编辑框 (QTextEdit: txtBroadcast)
│       │   ├── 广播信息按钮 (QPushButton: btnBroadcast)
│       │   └── 广播历史列表 (QListWidget: listBroadcastHistory)
│       └── 本地模型参数区 (QGroupBox)
│           ├── SFace 余弦阈值调节 (QDoubleSpinBox / QSlider，默认 0.40)
│           └── 防连刷冷却秒数 & 迟到/早退界限展示
└── 下半区：日历考勤联动与员工档案表 (QHBoxLayout，左右比例约 4 : 8)
    ├── 左侧：考勤日历 (QGroupBox + QCalendarWidget: calendarAttendance)
    │   └── 连接信号 clicked(const QDate &date) 触发右侧表格刷新
    └── 右侧：员工信息与当日考勤表 (QGroupBox + QVBoxLayout)
        ├── 顶部统计条：当前选中日期 + 正常/迟到请假/缺勤人数统计徽章 + 搜索过滤框
        └── 员工与考勤数据表 (QTableWidget / QTableView: tblEmployees)
            └── 列：工号 | 姓名 | 身份证号 | 电话 | 家庭住址 | 人脸特征状态 | 当日考勤(是否缺勤)
```

---

## 3. 视觉与交互状态约定

| 场景 | 视觉反馈规范 |
| :--- | :--- |
| 前端检测正常（单人正脸） | 摄像头画面绘制**绿色**四角追踪框 + 5 个关键点，允许点击打卡/抓拍 |
| 前端检测异常（无人/多人/过小） | 画面显示**黄色/红色**提示文案（如“检测到 2 张人脸，请单人识别”），禁用打卡提交 |
| 识别通过（打卡/门禁） | 结果条高亮绿色，展示姓名、工号、余弦分数与时间戳，写入本机流水 |
| 识别失败（陌生人/已离职） | 结果条高亮红色，明确提示“未注册或门禁已停用”，拒绝写入考勤与放行 |
| 日历当日考勤状态着色 | 正常（绿色）、迟到/早退/请假（琥珀色/黄色）、缺勤（红色加粗）、已离职（灰色） |
