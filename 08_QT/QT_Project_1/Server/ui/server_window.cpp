/**
 * @file server_window.cpp
 * @brief ServerWindow 的具体实现：管理台布局、后端装配、审批流、日历联动与无边框缩放。
 *
 * 【核心机制总览】
 * 1. 严格关机顺序（~ServerWindow）：先断开并销毁 m_tcpServer（触发 m_shuttingDown 与线程池
 *    waitForDone），确保没有任何工作线程再使用 m_faceEngine/m_db，之后再关闭 m_db 并释放 ui；
 * 2. 日历联动考勤表：点击 QCalendarWidget 任意日期触发 refreshAttendanceTable(date)，联表查出
 *    全体员工的建档状态与当日打卡时间，按状态着色并汇总正常/警告/缺勤三枚徽章；当实时考勤打卡
 *    信号 attendanceUpdated(date) 到达时，仅当 date == m_selectedDate 才自动刷新当前视图；
 * 3. 四类审批闭环：
 *    - 入职批准：校验身份证唯一 -> SFace 提取 128D 特征 -> 写入员工表 -> refreshGallery() 立即生效；
 *    - 请假批准：事务写入起止日期 LEAVE 记录 -> 刷新当日考勤表；
 *    - 离职批准：员工状态置 RESIGNED -> refreshGallery() 立即从内存特征库剔除、停用门禁；
 *    - 备用金批准 / 各类驳回：更新 approval_requests 审核状态并刷新待办队列；
 * 4. 无边框圆角与系统缩放：结合 WA_TranslucentBackground、maximized 动态属性与 Qt6 原生
 *    startSystemResize() 实现现代桌面应用观感。
 */

#include "ui/server_window.h"
#include "ui_server_window.h"
#include "ui/server_title_bar.h"
#include "common/app_config.h"
#include "network/tcp_server.h"

#include <QCalendarWidget>
#include <QColor>
#include <QCoreApplication>
#include <QDebug>
#include <QDialog>
#include <QDialogButtonBox>
#include <QDir>
#include <QEvent>
#include <QFile>
#include <QFont>
#include <QFrame>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QJsonDocument>
#include <QJsonObject>
#include <QLabel>
#include <QListWidget>
#include <QMessageBox>
#include <QMouseEvent>
#include <QPixmap>
#include <QPushButton>
#include <QSlider>
#include <QStyle>
#include <QTabWidget>
#include <QTableWidget>
#include <QTableWidgetItem>
#include <QTextEdit>
#include <QVBoxLayout>
#include <QWindow>

#include <functional>

namespace {
/// 无边框窗口四边拖拽缩放的热区宽度（像素）
constexpr int kResizeMargin = 6;

/**
 * @brief 创建日历底部的“色点 + 说明文字”图例项。
 * @param dotObjectName 色点标签的 objectName（对应 QSS 中的 #dotSuccess/#dotWarning/#dotError）。
 * @param text          图例文字。
 * @param parent        父控件。
 * @return 包含圆点与标签的水平组合小部件。
 */
QWidget *createLegendDot(const QString &dotObjectName, const QString &text, QWidget *parent)
{
    auto *w = new QWidget(parent);
    auto *l = new QHBoxLayout(w);
    l->setContentsMargins(0, 0, 0, 0);
    l->setSpacing(5);

    auto *dot = new QLabel(w);
    dot->setObjectName(dotObjectName);
    dot->setFixedSize(8, 8);

    auto *lbl = new QLabel(text, w);
    lbl->setObjectName(QStringLiteral("mutedLabel"));

    l->addWidget(dot);
    l->addWidget(lbl);
    return w;
}

/**
 * @brief 安全解析审批申请中的 payload_json 字符串为 QJsonObject。
 * @param jsonStr 存储在数据库中的紧凑 JSON 文本。
 * @return 解析成功返回对应 JSON 对象，格式异常时返回空 QJsonObject。
 */
QJsonObject parsePayloadObject(const QString &jsonStr)
{
    const QJsonDocument doc = QJsonDocument::fromJson(jsonStr.toUtf8());
    return doc.isObject() ? doc.object() : QJsonObject();
}

/**
 * @brief 将上下班打卡时间（"HH:mm:ss"）格式化为考勤状态后缀（截取到分钟 "HH:mm"）。
 * @param inTime  上班打卡时间字符串（可为空）。
 * @param outTime 下班打卡时间字符串（可为空）。
 * @return 如 " (08:55 - 18:05)"、" (09:10)"、" (下班 17:40)" 或空字符串。
 */
QString formatTimeSuffix(const QString &inTime, const QString &outTime)
{
    if (!inTime.isEmpty() && !outTime.isEmpty()) {
        return QStringLiteral(" (%1 - %2)").arg(inTime.left(5), outTime.left(5));
    }
    if (!inTime.isEmpty()) {
        return QStringLiteral(" (%1)").arg(inTime.left(5));
    }
    if (!outTime.isEmpty()) {
        return QStringLiteral(" (下班 %1)").arg(outTime.left(5));
    }
    return QString();
}
} // namespace

ServerWindow::ServerWindow(QWidget *parent)
    : QMainWindow(parent)
    , ui(new Ui::ServerWindow)
    , m_selectedDate(QDate::currentDate())
{
    ui->setupUi(this);

    // 启用无边框透明背景窗口，使内部 m_rootFrame 的圆角边框能干净呈现；
    // 开启 mouseTracking 以便未按下鼠标时也能在窗口边缘动态切换缩放光标
    setWindowFlags(Qt::FramelessWindowHint | Qt::Window);
    setAttribute(Qt::WA_TranslucentBackground, true);
    setMouseTracking(true);
    setMinimumSize(1120, 740);
    resize(1240, 820);

    // 构造顺序：先搭 UI 控件，再套用 QSS 主题，最后启动数据库/模型/TCP 服务并填充初始数据
    buildUi();
    applyTheme(false); // 默认亮色主题，可点击标题栏按钮一键切换暗色
    initializeBackend();
}

ServerWindow::~ServerWindow()
{
    // 严格关机拆解顺序（防止悬空指针与跨线程竞态）：
    // 1. 先断开 m_tcpServer 信号并手动 delete：其析构会置位 m_shuttingDown、断开所有 Socket，
    //    并阻塞 waitForDone() 等待所有正在使用 m_faceEngine 的工作线程完全退出；
    // 2. 此时已无任何网络回调或后台推理任务，安全关闭 SQLite 数据库连接；
    // 3. 释放 Qt Designer UI 壳；随后 C++ 自动按逆序析构 m_faceEngine 与 m_db 成员
    if (m_tcpServer) {
        m_tcpServer->disconnect(this);
        delete m_tcpServer;
        m_tcpServer = nullptr;
    }
    m_db.close();
    delete ui;
}

QTableWidget *ServerWindow::createStyledTable(const QStringList &headers, QWidget *parent)
{
    auto *table = new QTableWidget(0, headers.size(), parent);
    table->setObjectName(QStringLiteral("dataTable"));
    table->setHorizontalHeaderLabels(headers);
    table->setEditTriggers(QAbstractItemView::NoEditTriggers);
    table->setSelectionBehavior(QAbstractItemView::SelectRows);
    table->setSelectionMode(QAbstractItemView::SingleSelection);
    table->setAlternatingRowColors(false);
    table->verticalHeader()->setVisible(false);
    table->verticalHeader()->setDefaultSectionSize(38);
    // 最后一列自动填满剩余宽度，同时允许管理员手动拖拽调整前几列宽度
    table->horizontalHeader()->setStretchLastSection(true);
    table->horizontalHeader()->setSectionResizeMode(QHeaderView::Interactive);
    table->setShowGrid(false);
    return table;
}

void ServerWindow::buildUi()
{
    // 隐藏 QMainWindow 默认菜单栏与状态栏，改由自定义标题栏与卡片内徽章呈现状态
    if (ui->menubar) ui->menubar->hide();
    if (ui->statusbar) ui->statusbar->hide();

    auto *outerLayout = new QVBoxLayout(ui->centralwidget);
    outerLayout->setContentsMargins(0, 0, 0, 0);
    outerLayout->setSpacing(0);

    // 根容器 QFrame 承担整个无边框窗口的圆角裁剪、外描边与背景色（通过 maximized 动态属性切换直角）
    m_rootFrame = new QFrame(ui->centralwidget);
    m_rootFrame->setObjectName(QStringLiteral("rootFrame"));
    m_rootFrame->setProperty("maximized", false);
    m_rootFrame->setMouseTracking(true);
    outerLayout->addWidget(m_rootFrame);

    auto *rootLayout = new QVBoxLayout(m_rootFrame);
    rootLayout->setContentsMargins(0, 0, 0, 0);
    rootLayout->setSpacing(0);

    // 1. 顶部自定义标题栏
    m_titleBar = new ServerTitleBar(m_rootFrame);
    rootLayout->addWidget(m_titleBar);
    connect(m_titleBar, &ServerTitleBar::themeToggleRequested, this, &ServerWindow::onToggleTheme);

    // 内容主布局容器（上下两行按 5:5 纵向平分）
    auto *contentWidget = new QWidget(m_rootFrame);
    auto *contentLayout = new QVBoxLayout(contentWidget);
    contentLayout->setContentsMargins(16, 14, 16, 16);
    contentLayout->setSpacing(14);

    // =========================================================================
    // 上半区：左 8（待办审批队列） + 右 4（全员广播 + 本地模型推理参数）
    // =========================================================================
    auto *upperRow = new QHBoxLayout();
    upperRow->setSpacing(14);

    // 左：待办审批队列卡片（四类自助业务按 Tab 分类处理）
    auto *approvalCard = new QFrame(contentWidget);
    approvalCard->setObjectName(QStringLiteral("panelCard"));
    auto *approvalLayout = new QVBoxLayout(approvalCard);
    approvalLayout->setContentsMargins(14, 12, 14, 12);
    approvalLayout->setSpacing(10);

    auto *lblApprovalTitle = new QLabel(QStringLiteral("待办审批队列"), approvalCard);
    lblApprovalTitle->setObjectName(QStringLiteral("sectionTitle"));
    approvalLayout->addWidget(lblApprovalTitle);

    m_approvalTabs = new QTabWidget(approvalCard);
    m_approvalTabs->setObjectName(QStringLiteral("approvalTabs"));

    m_tblRegister = createStyledTable(
        {QStringLiteral("申请编号"), QStringLiteral("姓名"), QStringLiteral("身份证号"), QStringLiteral("电话"), QStringLiteral("住址"), QStringLiteral("操作")},
        m_approvalTabs);
    m_tblRegister->setColumnWidth(0, 74);
    m_tblRegister->setColumnWidth(1, 78);
    m_tblRegister->setColumnWidth(2, 148);
    m_tblRegister->setColumnWidth(3, 102);
    m_tblRegister->setColumnWidth(4, 120);

    m_tblLeave = createStyledTable(
        {QStringLiteral("申请编号"), QStringLiteral("工号"), QStringLiteral("姓名"), QStringLiteral("类型"), QStringLiteral("起止日期"), QStringLiteral("事由"), QStringLiteral("操作")},
        m_approvalTabs);
    m_tblLeave->setColumnWidth(0, 70);
    m_tblLeave->setColumnWidth(1, 68);
    m_tblLeave->setColumnWidth(2, 74);
    m_tblLeave->setColumnWidth(3, 62);
    m_tblLeave->setColumnWidth(4, 165);
    m_tblLeave->setColumnWidth(5, 115);

    m_tblResign = createStyledTable(
        {QStringLiteral("申请编号"), QStringLiteral("工号"), QStringLiteral("姓名"), QStringLiteral("预计离职日"), QStringLiteral("说明"), QStringLiteral("操作")},
        m_approvalTabs);
    m_tblResign->setColumnWidth(0, 74);
    m_tblResign->setColumnWidth(1, 74);
    m_tblResign->setColumnWidth(2, 82);
    m_tblResign->setColumnWidth(3, 106);
    m_tblResign->setColumnWidth(4, 180);

    m_tblAdvance = createStyledTable(
        {QStringLiteral("申请编号"), QStringLiteral("工号"), QStringLiteral("姓名"), QStringLiteral("出差地点"), QStringLiteral("金额"), QStringLiteral("用途"), QStringLiteral("操作")},
        m_approvalTabs);
    m_tblAdvance->setColumnWidth(0, 70);
    m_tblAdvance->setColumnWidth(1, 68);
    m_tblAdvance->setColumnWidth(2, 74);
    m_tblAdvance->setColumnWidth(3, 96);
    m_tblAdvance->setColumnWidth(4, 92);
    m_tblAdvance->setColumnWidth(5, 130);

    m_approvalTabs->addTab(m_tblRegister, QStringLiteral("入职注册 (0)"));
    m_approvalTabs->addTab(m_tblLeave, QStringLiteral("请假申请 (0)"));
    m_approvalTabs->addTab(m_tblResign, QStringLiteral("离职申请 (0)"));
    m_approvalTabs->addTab(m_tblAdvance, QStringLiteral("出差备用金 (0)"));

    approvalLayout->addWidget(m_approvalTabs, 1);
    upperRow->addWidget(approvalCard, 8);

    // 右：广播通知 + 模型参数（纵向堆叠两张卡片）
    auto *upperRightCol = new QVBoxLayout();
    upperRightCol->setSpacing(12);

    // 全员广播通知卡片
    auto *broadcastCard = new QFrame(contentWidget);
    broadcastCard->setObjectName(QStringLiteral("panelCard"));
    auto *broadcastLayout = new QVBoxLayout(broadcastCard);
    broadcastLayout->setContentsMargins(14, 12, 14, 12);
    broadcastLayout->setSpacing(8);

    auto *lblBroadcastTitle = new QLabel(QStringLiteral("全员广播通知"), broadcastCard);
    lblBroadcastTitle->setObjectName(QStringLiteral("sectionTitle"));
    broadcastLayout->addWidget(lblBroadcastTitle);

    m_txtBroadcast = new QTextEdit(broadcastCard);
    m_txtBroadcast->setPlaceholderText(QStringLiteral("输入要推送给所有在线员工终端的通知内容..."));
    m_txtBroadcast->setFixedHeight(68);
    broadcastLayout->addWidget(m_txtBroadcast);

    auto *broadcastActionRow = new QHBoxLayout();
    auto *lblBroadcastHint = new QLabel(QStringLiteral("推送至全部在线 TCP 客户端"), broadcastCard);
    lblBroadcastHint->setObjectName(QStringLiteral("mutedLabel"));
    m_btnSendBroadcast = new QPushButton(QStringLiteral("广播信息"), broadcastCard);
    m_btnSendBroadcast->setObjectName(QStringLiteral("primaryBtn"));
    m_btnSendBroadcast->setCursor(Qt::PointingHandCursor);
    broadcastActionRow->addWidget(lblBroadcastHint);
    broadcastActionRow->addStretch();
    broadcastActionRow->addWidget(m_btnSendBroadcast);
    broadcastLayout->addLayout(broadcastActionRow);

    m_listBroadcastHistory = new QListWidget(broadcastCard);
    m_listBroadcastHistory->setObjectName(QStringLiteral("historyList"));
    m_listBroadcastHistory->setFixedHeight(74);
    m_listBroadcastHistory->setFocusPolicy(Qt::NoFocus);
    broadcastLayout->addWidget(m_listBroadcastHistory);

    connect(m_btnSendBroadcast, &QPushButton::clicked, this, &ServerWindow::onSendBroadcastClicked);

    // 本地模型推理参数卡片（支持热调节 SFace 余弦相似度阈值并实时下发给 TcpServer）
    auto *paramCard = new QFrame(contentWidget);
    paramCard->setObjectName(QStringLiteral("panelCard"));
    auto *paramLayout = new QVBoxLayout(paramCard);
    paramLayout->setContentsMargins(14, 12, 14, 12);
    paramLayout->setSpacing(8);

    auto *lblParamTitle = new QLabel(QStringLiteral("本地模型推理参数"), paramCard);
    lblParamTitle->setObjectName(QStringLiteral("sectionTitle"));
    paramLayout->addWidget(lblParamTitle);

    auto *thresholdHeader = new QHBoxLayout();
    auto *lblThName = new QLabel(QStringLiteral("SFace 余弦阈值"), paramCard);
    lblThName->setObjectName(QStringLiteral("mutedLabel"));
    m_lblThresholdVal = new QLabel(QStringLiteral("0.40"), paramCard);
    m_lblThresholdVal->setObjectName(QStringLiteral("monoBoldLabel"));
    thresholdHeader->addWidget(lblThName);
    thresholdHeader->addStretch();
    thresholdHeader->addWidget(m_lblThresholdVal);
    paramLayout->addLayout(thresholdHeader);

    // QSlider 仅支持整数步进，故用 30~60 映射 0.30~0.60（步长 0.01）
    m_sliderThreshold = new QSlider(Qt::Horizontal, paramCard);
    m_sliderThreshold->setRange(30, 60); // 对应 0.30 ~ 0.60
    m_sliderThreshold->setValue(40);
    paramLayout->addWidget(m_sliderThreshold);

    connect(m_sliderThreshold, &QSlider::valueChanged, this, [this](int val) {
        const double threshold = val / 100.0;
        m_lblThresholdVal->setText(QString::number(threshold, 'f', 2));
        if (m_tcpServer) {
            m_tcpServer->setCosineThreshold(threshold);
        }
        emit sfaceThresholdChanged(threshold);
    });

    auto *ruleRow = new QHBoxLayout();
    auto *lblCooldown = new QLabel(QStringLiteral("防连刷冷却：60 秒"), paramCard);
    lblCooldown->setObjectName(QStringLiteral("mutedLabel"));
    auto *lblLate = new QLabel(QStringLiteral("迟到界限：09:00"), paramCard);
    lblLate->setObjectName(QStringLiteral("mutedLabel"));
    ruleRow->addWidget(lblCooldown);
    ruleRow->addStretch();
    ruleRow->addWidget(lblLate);
    paramLayout->addLayout(ruleRow);

    upperRightCol->addWidget(broadcastCard, 1);
    upperRightCol->addWidget(paramCard);
    upperRow->addLayout(upperRightCol, 4);

    contentLayout->addLayout(upperRow, 5);

    // =========================================================================
    // 下半区：左 4（考勤日历） + 右 8（员工档案与当日考勤明细表）
    // =========================================================================
    auto *lowerRow = new QHBoxLayout();
    lowerRow->setSpacing(14);

    // 左：考勤日历卡片（点击日期联动刷新右侧考勤明细表）
    auto *calCard = new QFrame(contentWidget);
    calCard->setObjectName(QStringLiteral("panelCard"));
    auto *calLayout = new QVBoxLayout(calCard);
    calLayout->setContentsMargins(14, 12, 14, 12);
    calLayout->setSpacing(8);

    auto *lblCalTitle = new QLabel(QStringLiteral("考勤日历"), calCard);
    lblCalTitle->setObjectName(QStringLiteral("sectionTitle"));
    calLayout->addWidget(lblCalTitle);

    m_calendar = new QCalendarWidget(calCard);
    m_calendar->setObjectName(QStringLiteral("attendanceCalendar"));
    m_calendar->setGridVisible(false);
    m_calendar->setVerticalHeaderFormat(QCalendarWidget::NoVerticalHeader);
    calLayout->addWidget(m_calendar, 1);

    auto *legendRow = new QHBoxLayout();
    legendRow->setSpacing(12);
    legendRow->addWidget(createLegendDot(QStringLiteral("dotSuccess"), QStringLiteral("全员正常"), calCard));
    legendRow->addWidget(createLegendDot(QStringLiteral("dotWarning"), QStringLiteral("含请假/迟到"), calCard));
    legendRow->addWidget(createLegendDot(QStringLiteral("dotError"), QStringLiteral("含缺勤"), calCard));
    legendRow->addStretch();
    calLayout->addLayout(legendRow);

    connect(m_calendar, &QCalendarWidget::clicked, this, &ServerWindow::onCalendarDateClicked);

    lowerRow->addWidget(calCard, 4);

    // 右：员工档案与考勤明细表卡片
    auto *empCard = new QFrame(contentWidget);
    empCard->setObjectName(QStringLiteral("panelCard"));
    auto *empLayout = new QVBoxLayout(empCard);
    empLayout->setContentsMargins(14, 12, 14, 12);
    empLayout->setSpacing(10);

    auto *empHeader = new QHBoxLayout();
    m_lblSelectedDateTitle = new QLabel(empCard);
    m_lblSelectedDateTitle->setObjectName(QStringLiteral("sectionTitle"));

    m_lblStatNormal = new QLabel(QStringLiteral("正常 0"), empCard);
    m_lblStatNormal->setObjectName(QStringLiteral("statBadgeDefault"));
    m_lblStatWarning = new QLabel(QStringLiteral("请假/迟到 0"), empCard);
    m_lblStatWarning->setObjectName(QStringLiteral("statBadgeWarning"));
    m_lblStatAbsent = new QLabel(QStringLiteral("缺勤 0"), empCard);
    m_lblStatAbsent->setObjectName(QStringLiteral("statBadgeError"));

    empHeader->addWidget(m_lblSelectedDateTitle);
    empHeader->addStretch();
    empHeader->addWidget(m_lblStatNormal);
    empHeader->addWidget(m_lblStatWarning);
    empHeader->addWidget(m_lblStatAbsent);
    empLayout->addLayout(empHeader);

    m_tblEmployees = createStyledTable(
        {
            QStringLiteral("工号"),
            QStringLiteral("姓名"),
            QStringLiteral("身份证号"),
            QStringLiteral("电话"),
            QStringLiteral("家庭住址"),
            QStringLiteral("人脸特征"),
            QStringLiteral("当日考勤(是否缺勤)")
        },
        empCard);
    m_tblEmployees->setColumnWidth(0, 72);
    m_tblEmployees->setColumnWidth(1, 78);
    m_tblEmployees->setColumnWidth(2, 148);
    m_tblEmployees->setColumnWidth(3, 102);
    m_tblEmployees->setColumnWidth(4, 130);
    m_tblEmployees->setColumnWidth(5, 92);
    empLayout->addWidget(m_tblEmployees, 1);

    lowerRow->addWidget(empCard, 8);
    contentLayout->addLayout(lowerRow, 5);

    rootLayout->addWidget(contentWidget, 1);

    // 初始化当前日期标题
    m_lblSelectedDateTitle->setText(
        QStringLiteral("员工档案与 %1 考勤明细").arg(m_selectedDate.toString(QStringLiteral("yyyy-MM-dd"))));
}

QString ServerWindow::resolveAssetsDir() const
{
    // 按优先级探测 assets 目录：
    // 1. 构建目录结构：build/.../Server/AttendanceServer -> ../assets
    // 2. 打包部署结构：同级目录 assets
    // 3. 当前工作目录：./assets
    const QString appDir = QCoreApplication::applicationDirPath();
    const QStringList candidates = {
        QDir(appDir).filePath(QStringLiteral("../assets")),
        QDir(appDir).filePath(QStringLiteral("assets")),
        QDir::current().filePath(QStringLiteral("assets"))
    };
    for (const QString &cand : candidates) {
        if (QDir(cand).exists()) {
            return QDir(cand).absolutePath();
        }
    }
    return QDir(appDir).filePath(QStringLiteral("../assets"));
}

void ServerWindow::initializeBackend()
{
    const QString appDir = QCoreApplication::applicationDirPath();
    const QString assetsDir = resolveAssetsDir();

    // 1. 支持通过环境变量 FACEGATE_DATA_DIR 覆盖数据目录（便于自动化测试与多环境隔离）
    const QString envDataDir = qEnvironmentVariable("FACEGATE_DATA_DIR");
    const QString dataDir = envDataDir.isEmpty()
                                ? QDir(appDir).filePath(QStringLiteral("data"))
                                : envDataDir;
    const QString dbPath = QDir(dataDir).filePath(QStringLiteral("attendance.db"));
    const QString schemaPath = QDir(assetsDir).filePath(QStringLiteral("sql/schema.sql"));

    // 2. 初始化 SQLite 数据库并执行建表脚本
    QString dbErr;
    if (!m_db.open(dbPath, schemaPath, &dbErr)) {
        qWarning() << "[ServerWindow] Database init failed:" << dbErr;
    }

    // 3. 加载本地 YuNet + SFace ONNX 人脸识别模型
    const QString yunetPath = QDir(assetsDir).filePath(
        QStringLiteral("models/%1").arg(QLatin1String(common::kYuNetModelName)));
    const QString sfacePath = QDir(assetsDir).filePath(
        QStringLiteral("models/%1").arg(QLatin1String(common::kSFaceModelName)));

    QString modelErr;
    if (!m_faceEngine.loadModels(yunetPath, sfacePath, &modelErr)) {
        qWarning() << "[ServerWindow] FaceEngine loadModels failed:" << modelErr;
    }

    // 4. 创建 TcpServer 并连接全部后台事件信号至界面刷新槽
    m_tcpServer = new TcpServer(&m_db, &m_faceEngine, this);
    m_tcpServer->setDataDir(dataDir);
    m_tcpServer->setCosineThreshold(m_sliderThreshold->value() / 100.0);

    connect(m_tcpServer, &TcpServer::listenStateChanged,
            this, &ServerWindow::setListenStatus);
    connect(m_tcpServer, &TcpServer::galleryCountChanged,
            this, &ServerWindow::setGalleryCount);
    connect(m_tcpServer, &TcpServer::approvalRequestsUpdated,
            this, &ServerWindow::refreshApprovalTables);
    connect(m_tcpServer, &TcpServer::attendanceUpdated,
            this, [this](const QDate &date) {
                // 仅当实时打卡日期与管理员当前正在查看的日历日期一致时，才刷新明细表
                if (date == m_selectedDate) {
                    refreshAttendanceTable(m_selectedDate);
                }
            });

    // 5. 预热内存人脸特征库（同时触发 galleryCountChanged 更新标题栏人数）
    m_tcpServer->refreshGallery();

    // 6. 解析可选环境变量 FACEGATE_SERVER_PORT 并启动 TCP 监听
    quint16 port = common::kDefaultServerPort;
    const QString envPort = qEnvironmentVariable("FACEGATE_SERVER_PORT");
    if (!envPort.isEmpty()) {
        bool ok = false;
        const uint p = envPort.toUInt(&ok);
        if (ok && p > 0 && p <= 65535) {
            port = static_cast<quint16>(p);
        }
    }

    QString listenErr;
    if (!m_tcpServer->start(port, QHostAddress::Any, &listenErr)) {
        qWarning() << "[ServerWindow] TcpServer start failed:" << listenErr;
    }

    // 7. 首次加载界面数据：广播历史、四类待办审批表以及当日员工考勤表
    loadBroadcastHistory();
    refreshApprovalTables();
    refreshAttendanceTable(m_selectedDate);
}

void ServerWindow::loadBroadcastHistory()
{
    m_listBroadcastHistory->clear();
    const auto logs = m_db.loadRecentBroadcasts(50);
    for (const auto &log : logs) {
        const QString entry = QStringLiteral("• %1  %2").arg(log.createdAt, log.content);
        m_listBroadcastHistory->addItem(entry);
    }
}

QWidget *ServerWindow::createActionButtonsWidget(QWidget *parent,
                                                 bool showPreview,
                                                 const std::function<void()> &onPreview,
                                                 const std::function<void()> &onApprove,
                                                 const std::function<void()> &onReject)
{
    auto *container = new QWidget(parent);
    auto *layout = new QHBoxLayout(container);
    layout->setContentsMargins(2, 2, 2, 2);
    layout->setSpacing(6);

    // 仅入职注册审批行显示“人脸”预览按钮，便于管理员先目视核验抓拍照再决定是否建档
    if (showPreview) {
        auto *btnPreview = new QPushButton(QStringLiteral("人脸"), container);
        btnPreview->setCursor(Qt::PointingHandCursor);
        btnPreview->setStyleSheet(QStringLiteral(
            "QPushButton { background-color: #2563eb; color: #ffffff; border: none; "
            "border-radius: 5px; padding: 3px 8px; font-size: 11px; font-weight: 600; }"
            "QPushButton:hover { background-color: #1d4ed8; }"));
        connect(btnPreview, &QPushButton::clicked, this, [onPreview]() {
            if (onPreview) onPreview();
        });
        layout->addWidget(btnPreview);
    }

    auto *btnApprove = new QPushButton(QStringLiteral("批准"), container);
    btnApprove->setCursor(Qt::PointingHandCursor);
    btnApprove->setStyleSheet(QStringLiteral(
        "QPushButton { background-color: #16a34a; color: #ffffff; border: none; "
        "border-radius: 5px; padding: 3px 8px; font-size: 11px; font-weight: 600; }"
        "QPushButton:hover { background-color: #15803d; }"));
    connect(btnApprove, &QPushButton::clicked, this, [onApprove]() {
        if (onApprove) onApprove();
    });
    layout->addWidget(btnApprove);

    auto *btnReject = new QPushButton(QStringLiteral("驳回"), container);
    btnReject->setCursor(Qt::PointingHandCursor);
    btnReject->setStyleSheet(QStringLiteral(
        "QPushButton { background-color: #dc2626; color: #ffffff; border: none; "
        "border-radius: 5px; padding: 3px 8px; font-size: 11px; font-weight: 600; }"
        "QPushButton:hover { background-color: #b91c1c; }"));
    connect(btnReject, &QPushButton::clicked, this, [onReject]() {
        if (onReject) onReject();
    });
    layout->addWidget(btnReject);

    layout->addStretch();
    return container;
}

void ServerWindow::refreshApprovalTables()
{
    // 分别查询四类处于 PENDING 状态的工单，并同步刷新 4 个 Tab 标题中的待办数量
    const auto regList = m_db.loadPendingApprovals(QStringLiteral("REGISTER"));
    const auto leaveList = m_db.loadPendingApprovals(QStringLiteral("LEAVE"));
    const auto resignList = m_db.loadPendingApprovals(QStringLiteral("RESIGN"));
    const auto advanceList = m_db.loadPendingApprovals(QStringLiteral("ADVANCE"));

    updateApprovalTabCounts(regList.size(), leaveList.size(), resignList.size(), advanceList.size());

    // 1. 入职注册表（绑定“人脸预览 / 批准 / 驳回”三个操作按钮）
    m_tblRegister->setRowCount(regList.size());
    for (int i = 0; i < regList.size(); ++i) {
        const auto &req = regList.at(i);
        const QJsonObject p = parsePayloadObject(req.payloadJson);
        m_tblRegister->setItem(i, 0, new QTableWidgetItem(QStringLiteral("#%1").arg(req.id)));
        m_tblRegister->setItem(i, 1, new QTableWidgetItem(req.applicantName));
        m_tblRegister->setItem(i, 2, new QTableWidgetItem(p.value(QStringLiteral("id_card")).toString()));
        m_tblRegister->setItem(i, 3, new QTableWidgetItem(p.value(QStringLiteral("phone")).toString()));
        m_tblRegister->setItem(i, 4, new QTableWidgetItem(p.value(QStringLiteral("address")).toString()));
        m_tblRegister->setCellWidget(
            i, 5,
            createActionButtonsWidget(
                m_tblRegister,
                true,
                [this, req]() { previewRegisterFace(req); },
                [this, id = req.id]() { approveRegisterRequest(id); },
                [this, id = req.id]() { rejectApprovalRequest(id); }));
    }

    // 2. 请假申请表
    m_tblLeave->setRowCount(leaveList.size());
    for (int i = 0; i < leaveList.size(); ++i) {
        const auto &req = leaveList.at(i);
        const QJsonObject p = parsePayloadObject(req.payloadJson);
        const QString range = QStringLiteral("%1 ~ %2")
                                  .arg(p.value(QStringLiteral("start_date")).toString(),
                                       p.value(QStringLiteral("end_date")).toString());
        m_tblLeave->setItem(i, 0, new QTableWidgetItem(QStringLiteral("#%1").arg(req.id)));
        m_tblLeave->setItem(i, 1, new QTableWidgetItem(req.empId));
        m_tblLeave->setItem(i, 2, new QTableWidgetItem(req.applicantName));
        m_tblLeave->setItem(i, 3, new QTableWidgetItem(p.value(QStringLiteral("leave_type")).toString()));
        m_tblLeave->setItem(i, 4, new QTableWidgetItem(range));
        m_tblLeave->setItem(i, 5, new QTableWidgetItem(p.value(QStringLiteral("reason")).toString()));
        m_tblLeave->setCellWidget(
            i, 6,
            createActionButtonsWidget(
                m_tblLeave,
                false,
                nullptr,
                [this, id = req.id]() { approveLeaveRequest(id); },
                [this, id = req.id]() { rejectApprovalRequest(id); }));
    }

    // 3. 离职申请表
    m_tblResign->setRowCount(resignList.size());
    for (int i = 0; i < resignList.size(); ++i) {
        const auto &req = resignList.at(i);
        const QJsonObject p = parsePayloadObject(req.payloadJson);
        m_tblResign->setItem(i, 0, new QTableWidgetItem(QStringLiteral("#%1").arg(req.id)));
        m_tblResign->setItem(i, 1, new QTableWidgetItem(req.empId));
        m_tblResign->setItem(i, 2, new QTableWidgetItem(req.applicantName));
        m_tblResign->setItem(i, 3, new QTableWidgetItem(p.value(QStringLiteral("leave_date")).toString()));
        m_tblResign->setItem(i, 4, new QTableWidgetItem(p.value(QStringLiteral("reason")).toString()));
        m_tblResign->setCellWidget(
            i, 5,
            createActionButtonsWidget(
                m_tblResign,
                false,
                nullptr,
                [this, id = req.id]() { approveResignRequest(id); },
                [this, id = req.id]() { rejectApprovalRequest(id); }));
    }

    // 4. 出差备用金表
    m_tblAdvance->setRowCount(advanceList.size());
    for (int i = 0; i < advanceList.size(); ++i) {
        const auto &req = advanceList.at(i);
        const QJsonObject p = parsePayloadObject(req.payloadJson);
        const QString amountStr = QStringLiteral("¥%1 (%2天)")
                                      .arg(QString::number(p.value(QStringLiteral("amount")).toDouble(), 'f', 2))
                                      .arg(p.value(QStringLiteral("days")).toInt());
        m_tblAdvance->setItem(i, 0, new QTableWidgetItem(QStringLiteral("#%1").arg(req.id)));
        m_tblAdvance->setItem(i, 1, new QTableWidgetItem(req.empId));
        m_tblAdvance->setItem(i, 2, new QTableWidgetItem(req.applicantName));
        m_tblAdvance->setItem(i, 3, new QTableWidgetItem(p.value(QStringLiteral("destination")).toString()));
        m_tblAdvance->setItem(i, 4, new QTableWidgetItem(amountStr));
        m_tblAdvance->setItem(i, 5, new QTableWidgetItem(p.value(QStringLiteral("reason")).toString()));
        m_tblAdvance->setCellWidget(
            i, 6,
            createActionButtonsWidget(
                m_tblAdvance,
                false,
                nullptr,
                [this, id = req.id]() { approveAdvanceRequest(id); },
                [this, id = req.id]() { rejectApprovalRequest(id); }));
    }
}

void ServerWindow::previewRegisterFace(const common::ApprovalRequest &req)
{
    // 构建模态对话框展示申请人磁盘照片（等比平滑缩放至 260x260）与表单文字信息
    QDialog dlg(this);
    dlg.setWindowTitle(QStringLiteral("入职人脸照片预览 — #%1 %2").arg(req.id).arg(req.applicantName));
    dlg.setMinimumWidth(360);

    auto *layout = new QVBoxLayout(&dlg);
    layout->setContentsMargins(16, 16, 16, 16);
    layout->setSpacing(10);

    auto *lblPhoto = new QLabel(&dlg);
    lblPhoto->setAlignment(Qt::AlignCenter);
    lblPhoto->setMinimumSize(260, 260);
    lblPhoto->setStyleSheet(QStringLiteral("border: 1px solid #cbd5e1; border-radius: 8px; background: #0f172a;"));

    QPixmap pix(req.faceImgPath);
    if (!pix.isNull()) {
        lblPhoto->setPixmap(pix.scaled(260, 260, Qt::KeepAspectRatio, Qt::SmoothTransformation));
    } else {
        lblPhoto->setText(QStringLiteral("无法加载人脸照片：\n%1").arg(req.faceImgPath));
    }
    layout->addWidget(lblPhoto);

    const QJsonObject p = parsePayloadObject(req.payloadJson);
    auto *lblInfo = new QLabel(
        QStringLiteral("姓名：%1\n身份证号：%2\n联系电话：%3\n家庭住址：%4\n提交时间：%5")
            .arg(req.applicantName,
                 p.value(QStringLiteral("id_card")).toString(),
                 p.value(QStringLiteral("phone")).toString(),
                 p.value(QStringLiteral("address")).toString(),
                 req.createdAt),
        &dlg);
    lblInfo->setWordWrap(true);
    layout->addWidget(lblInfo);

    auto *btnBox = new QDialogButtonBox(QDialogButtonBox::Close, &dlg);
    connect(btnBox, &QDialogButtonBox::rejected, &dlg, &QDialog::reject);
    layout->addWidget(btnBox);

    dlg.exec();
}

void ServerWindow::approveRegisterRequest(qint64 requestId)
{
    // 1. 回查待审工单并二次校验身份证唯一性（防止审批前已有同身份证号的另一条申请被批准）
    common::ApprovalRequest req;
    if (!m_db.getApprovalRequest(requestId, req)) {
        QMessageBox::warning(this, QStringLiteral("审批失败"), QStringLiteral("未找到该入职申请记录"));
        return;
    }

    const QJsonObject p = parsePayloadObject(req.payloadJson);
    const QString idCard = p.value(QStringLiteral("id_card")).toString().trimmed();
    if (m_db.existsIdCard(idCard)) {
        QMessageBox::warning(this, QStringLiteral("审批失败"),
                             QStringLiteral("身份证号 %1 已在员工库中存在，请驳回重复申请").arg(idCard));
        return;
    }

    // 2. 调用 FaceEngine 从入职照片提取 128 维（512 字节）人脸特征；若无人脸或多人脸则中止审批
    QByteArray embedding;
    QString featErr;
    if (!m_faceEngine.extractSingleFaceFeatureFromFile(req.faceImgPath, embedding, &featErr)) {
        QMessageBox::warning(this, QStringLiteral("特征提取失败"),
                             QStringLiteral("无法提取该照片的 128 维人脸特征：%1").arg(featErr));
        return;
    }

    // 3. 写入 employees 表（insertEmployee 内部自动生成递增工号如 E1001 并回填 emp.empId）
    common::EmployeeRecord emp;
    emp.name = req.applicantName;
    emp.idCard = idCard;
    emp.phone = p.value(QStringLiteral("phone")).toString().trimmed();
    emp.address = p.value(QStringLiteral("address")).toString().trimmed();
    emp.faceImgPath = req.faceImgPath;
    emp.faceEmbedding = embedding;
    emp.status = QStringLiteral("ACTIVE");

    QString dbErr;
    if (!m_db.insertEmployee(emp, &dbErr)) {
        QMessageBox::warning(this, QStringLiteral("入库失败"), dbErr);
        return;
    }

    // 4. 更新审批单状态为 APPROVED，立即刷新 TcpServer 内存特征库（新员工即可刷脸）并刷新界面
    m_db.updateApprovalStatus(requestId, QStringLiteral("APPROVED"),
                              QStringLiteral("已批准并分配工号 %1").arg(emp.empId));

    if (m_tcpServer) {
        m_tcpServer->refreshGallery();
    }
    refreshApprovalTables();
    refreshAttendanceTable(m_selectedDate);
}

void ServerWindow::approveLeaveRequest(qint64 requestId)
{
    common::ApprovalRequest req;
    if (!m_db.getApprovalRequest(requestId, req)) {
        QMessageBox::warning(this, QStringLiteral("审批失败"), QStringLiteral("未找到该请假申请记录"));
        return;
    }

    // 1. 解析起止日期，在数据库事务内批量写入每日 LEAVE 状态
    const QJsonObject p = parsePayloadObject(req.payloadJson);
    const QDate startDate = QDate::fromString(p.value(QStringLiteral("start_date")).toString(), QStringLiteral("yyyy-MM-dd"));
    const QDate endDate = QDate::fromString(p.value(QStringLiteral("end_date")).toString(), QStringLiteral("yyyy-MM-dd"));

    QString dbErr;
    if (!m_db.markLeaveDateRange(req.empId, startDate, endDate, &dbErr)) {
        QMessageBox::warning(this, QStringLiteral("请假写入失败"), dbErr);
        return;
    }

    // 2. 更新审批单状态并同步刷新审批队列与当前所选日期考勤表
    m_db.updateApprovalStatus(requestId, QStringLiteral("APPROVED"), QStringLiteral("已批准请假"));
    refreshApprovalTables();
    refreshAttendanceTable(m_selectedDate);
}

void ServerWindow::approveResignRequest(qint64 requestId)
{
    common::ApprovalRequest req;
    if (!m_db.getApprovalRequest(requestId, req)) {
        QMessageBox::warning(this, QStringLiteral("审批失败"), QStringLiteral("未找到该离职申请记录"));
        return;
    }

    // 1. 将员工档案置为 RESIGNED（软删除保留历史考勤可追溯性，同时停用其门禁与打卡资格）
    QString dbErr;
    if (!m_db.setEmployeeStatus(req.empId, QStringLiteral("RESIGNED"), &dbErr)) {
        QMessageBox::warning(this, QStringLiteral("离职处理失败"), dbErr);
        return;
    }

    // 2. 标记审批通过并立即刷新内存特征库，使该员工特征立刻从 1:N 检索列表中移除
    m_db.updateApprovalStatus(requestId, QStringLiteral("APPROVED"), QStringLiteral("已批准离职并停用门禁"));
    if (m_tcpServer) {
        m_tcpServer->refreshGallery();
    }
    refreshApprovalTables();
    refreshAttendanceTable(m_selectedDate);
}

void ServerWindow::approveAdvanceRequest(qint64 requestId)
{
    QString dbErr;
    if (!m_db.updateApprovalStatus(requestId, QStringLiteral("APPROVED"), QStringLiteral("已批准备用金申请"), &dbErr)) {
        QMessageBox::warning(this, QStringLiteral("审批失败"), dbErr);
        return;
    }
    refreshApprovalTables();
}

void ServerWindow::rejectApprovalRequest(qint64 requestId)
{
    QString dbErr;
    if (!m_db.updateApprovalStatus(requestId, QStringLiteral("REJECTED"), QStringLiteral("管理员已驳回"), &dbErr)) {
        QMessageBox::warning(this, QStringLiteral("驳回失败"), dbErr);
        return;
    }
    refreshApprovalTables();
}

void ServerWindow::refreshAttendanceTable(const QDate &date)
{
    // 1. 更新当前选中日期与右侧卡片标题
    m_selectedDate = date.isValid() ? date : QDate::currentDate();
    m_lblSelectedDateTitle->setText(
        QStringLiteral("员工档案与 %1 考勤明细").arg(m_selectedDate.toString(QStringLiteral("yyyy-MM-dd"))));

    // 2. 联表查询指定日期全量员工档案与考勤状态
    const auto records = m_db.queryDailyEmployeeAttendance(m_selectedDate);
    m_tblEmployees->setRowCount(records.size());

    int normalCnt = 0;
    int warningCnt = 0;
    int absentCnt = 0;

    for (int i = 0; i < records.size(); ++i) {
        const auto &rec = records.at(i);

        m_tblEmployees->setItem(i, 0, new QTableWidgetItem(rec.empId));
        m_tblEmployees->setItem(i, 1, new QTableWidgetItem(rec.empName));
        m_tblEmployees->setItem(i, 2, new QTableWidgetItem(rec.idCard));
        m_tblEmployees->setItem(i, 3, new QTableWidgetItem(rec.phone));
        m_tblEmployees->setItem(i, 4, new QTableWidgetItem(rec.address));

        // 第 5 列：人脸特征建档状态（离职优先显示“已停用”）
        QString featText;
        if (rec.empStatus == QStringLiteral("RESIGNED")) {
            featText = QStringLiteral("已停用");
        } else if (rec.hasEmbedding) {
            featText = QStringLiteral("128D 已建档");
        } else {
            featText = QStringLiteral("未提取");
        }
        auto *featItem = new QTableWidgetItem(featText);
        if (rec.empStatus == QStringLiteral("RESIGNED")) {
            featItem->setForeground(QColor(QStringLiteral("#6b7280")));
        }
        m_tblEmployees->setItem(i, 5, featItem);

        // 第 6 列：当日考勤状态（按业务含义着色：绿=正常、橙=迟到/早退/请假、灰=已离职、红粗=缺勤）
        const QString timeSuffix = formatTimeSuffix(rec.clockInTime, rec.clockOutTime);
        QString statusDisplay;
        QColor statusColor(QStringLiteral("#16a34a"));
        bool bold = false;

        if (rec.status == QStringLiteral("NORMAL")) {
            ++normalCnt;
            statusDisplay = QStringLiteral("正常") + timeSuffix;
            statusColor = QColor(QStringLiteral("#16a34a"));
        } else if (rec.status == QStringLiteral("LATE")) {
            ++warningCnt;
            statusDisplay = QStringLiteral("迟到") + timeSuffix;
            statusColor = QColor(QStringLiteral("#d97706"));
        } else if (rec.status == QStringLiteral("EARLY_LEAVE")) {
            ++warningCnt;
            statusDisplay = QStringLiteral("早退") + timeSuffix;
            statusColor = QColor(QStringLiteral("#d97706"));
        } else if (rec.status == QStringLiteral("LEAVE")) {
            ++warningCnt;
            statusDisplay = QStringLiteral("请假");
            statusColor = QColor(QStringLiteral("#d97706"));
        } else if (rec.status == QStringLiteral("RESIGNED")) {
            statusDisplay = QStringLiteral("已离职");
            statusColor = QColor(QStringLiteral("#6b7280"));
        } else {
            ++absentCnt;
            statusDisplay = QStringLiteral("缺勤");
            statusColor = QColor(QStringLiteral("#dc2626"));
            bold = true;
        }

        auto *statusItem = new QTableWidgetItem(statusDisplay);
        statusItem->setForeground(statusColor);
        if (bold) {
            QFont f = statusItem->font();
            f.setBold(true);
            statusItem->setFont(f);
        }
        m_tblEmployees->setItem(i, 6, statusItem);
    }

    // 3. 更新表格右上角三枚统计徽章
    setDailyStats(normalCnt, warningCnt, absentCnt);
}

void ServerWindow::applyTheme(bool dark)
{
    m_darkTheme = dark;
    m_titleBar->setDarkThemeChecked(dark);

    // 从编译进可执行文件的 Qt 资源系统（resources.qrc）读取对应 QSS 样式表
    const QString path = dark
                             ? QStringLiteral(":/server/styles/theme_dark.qss")
                             : QStringLiteral(":/server/styles/theme_light.qss");
    QFile file(path);
    if (file.open(QIODevice::ReadOnly | QIODevice::Text)) {
        setStyleSheet(QString::fromUtf8(file.readAll()));
    }
}

void ServerWindow::onToggleTheme()
{
    applyTheme(!m_darkTheme);
}

void ServerWindow::onSendBroadcastClicked()
{
    const QString text = m_txtBroadcast->toPlainText().trimmed();
    if (text.isEmpty()) {
        return;
    }

    // 调用 TcpServer 落库并向所有在线客户端推送，成功后将新条目插到历史列表顶部
    QString createdAt;
    QString err;
    if (m_tcpServer && !m_tcpServer->broadcastMessage(text, &createdAt, &err)) {
        QMessageBox::warning(this, QStringLiteral("广播失败"), err);
        return;
    }

    const QString entry = QStringLiteral("• %1  %2").arg(createdAt, text);
    m_listBroadcastHistory->insertItem(0, entry);
    m_txtBroadcast->clear();

    emit broadcastRequested(text);
}

void ServerWindow::onCalendarDateClicked(const QDate &date)
{
    refreshAttendanceTable(date);
    emit attendanceDateSelected(date);
}

void ServerWindow::setListenStatus(bool listening, const QString &endpoint, int onlineClients)
{
    m_titleBar->setListenStatus(listening, endpoint, onlineClients);
}

void ServerWindow::setGalleryCount(int count)
{
    m_titleBar->setGalleryCount(count);
}

void ServerWindow::setDailyStats(int normalCount, int leaveOrLateCount, int absentCount)
{
    m_lblStatNormal->setText(QStringLiteral("正常 %1").arg(normalCount));
    m_lblStatWarning->setText(QStringLiteral("请假/迟到 %1").arg(leaveOrLateCount));
    m_lblStatAbsent->setText(QStringLiteral("缺勤 %1").arg(absentCount));
}

void ServerWindow::updateApprovalTabCounts(int regCnt, int leaveCnt, int resignCnt, int advanceCnt)
{
    m_approvalTabs->setTabText(0, QStringLiteral("入职注册 (%1)").arg(regCnt));
    m_approvalTabs->setTabText(1, QStringLiteral("请假申请 (%1)").arg(leaveCnt));
    m_approvalTabs->setTabText(2, QStringLiteral("离职申请 (%1)").arg(resignCnt));
    m_approvalTabs->setTabText(3, QStringLiteral("出差备用金 (%1)").arg(advanceCnt));
}

void ServerWindow::changeEvent(QEvent *event)
{
    // 窗口最大化时通过动态属性 maximized=true 取消圆角与外边框，铺满屏幕更贴合原生体验
    if (event->type() == QEvent::WindowStateChange && m_rootFrame) {
        m_rootFrame->setProperty("maximized", isMaximized());
        m_rootFrame->style()->unpolish(m_rootFrame);
        m_rootFrame->style()->polish(m_rootFrame);
    }
    QMainWindow::changeEvent(event);
}

Qt::Edges ServerWindow::hitTestEdges(const QPoint &pos) const
{
    // 最大化状态下禁止边缘缩放
    if (isMaximized()) {
        return {};
    }
    Qt::Edges edges;
    if (pos.x() <= kResizeMargin) edges |= Qt::LeftEdge;
    if (pos.x() >= width() - kResizeMargin) edges |= Qt::RightEdge;
    if (pos.y() <= kResizeMargin) edges |= Qt::TopEdge;
    if (pos.y() >= height() - kResizeMargin) edges |= Qt::BottomEdge;
    return edges;
}

void ServerWindow::mousePressEvent(QMouseEvent *event)
{
    // 左键点中边缘热区时委托窗口管理器执行原生八向缩放（兼容 Wayland 与 X11）
    if (event->button() == Qt::LeftButton && windowHandle()) {
        const Qt::Edges edges = hitTestEdges(event->position().toPoint());
        if (edges != Qt::Edges()) {
            windowHandle()->startSystemResize(edges);
            event->accept();
            return;
        }
    }
    QMainWindow::mousePressEvent(event);
}

void ServerWindow::mouseMoveEvent(QMouseEvent *event)
{
    // 根据鼠标命中的边或角组合实时更新双向/斜向缩放光标
    const Qt::Edges edges = hitTestEdges(event->position().toPoint());
    if ((edges == (Qt::LeftEdge | Qt::TopEdge)) || (edges == (Qt::RightEdge | Qt::BottomEdge))) {
        setCursor(Qt::SizeFDiagCursor);
    } else if ((edges == (Qt::RightEdge | Qt::TopEdge)) || (edges == (Qt::LeftEdge | Qt::BottomEdge))) {
        setCursor(Qt::SizeBDiagCursor);
    } else if (edges & (Qt::LeftEdge | Qt::RightEdge)) {
        setCursor(Qt::SizeHorCursor);
    } else if (edges & (Qt::TopEdge | Qt::BottomEdge)) {
        setCursor(Qt::SizeVerCursor);
    } else {
        unsetCursor();
    }
    QMainWindow::mouseMoveEvent(event);
}
