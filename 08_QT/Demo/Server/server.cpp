#include "server.h"
#include "ui_server.h"
#include "network/tcp_server.h"

#include <QAbstractItemView>
#include <QByteArray>
#include <QCalendarWidget>
#include <QCoreApplication>
#include <QDate>
#include <QDebug>
#include <QFrame>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QJsonObject>
#include <QLabel>
#include <QListWidget>
#include <QPushButton>
#include <QSlider>
#include <QTabWidget>
#include <QTableWidget>
#include <QTcpSocket>
#include <QTextEdit>
#include <QTime>
#include <QVBoxLayout>
#include <QDateTime>
#include <QJsonDocument>
#include <QMessageBox>
#include <QTimer>

Server::Server(QWidget *parent)
    : QMainWindow(parent)
    , ui(new Ui::Server)
{
    ui->setupUi(this);
    setMinimumSize(1120, 740);
    resize(1240, 820);
    buildUi();
    initDB();
    initFaceEngine();
    initNetwork();
}

Server::~Server()
{
    delete ui;
}

QTableWidget *Server::createTable(const QStringList &headers, QWidget *parent)
{
    auto *table = new QTableWidget(0, headers.size(), parent);
    table->setHorizontalHeaderLabels(headers);
    table->setEditTriggers(QAbstractItemView::NoEditTriggers);
    table->setSelectionBehavior(QAbstractItemView::SelectRows);
    table->setSelectionMode(QAbstractItemView::SingleSelection);
    table->verticalHeader()->setVisible(false);
    table->verticalHeader()->setDefaultSectionSize(36);
    table->horizontalHeader()->setStretchLastSection(true);
    table->horizontalHeader()->setSectionResizeMode(QHeaderView::Interactive);
    return table;
}

void Server::buildUi()
{
    // 隐藏 .ui 默认菜单栏与状态栏
    if (ui->menubar) {
        ui->menubar->hide();
    }
    if (ui->statusbar) {
        ui->statusbar->hide();
    }

    // 根容器：上（标题栏） + 下（主体内容区）
    auto *root = new QVBoxLayout(ui->centralwidget);
    root->setContentsMargins(12, 12, 12, 12);
    root->setSpacing(12);

    // ==================== 1. 顶部标题栏 ====================
    auto *titleBar = new QFrame(ui->centralwidget);
    titleBar->setFrameShape(QFrame::Box);
    titleBar->setFixedHeight(50);

    auto *titleLayout = new QHBoxLayout(titleBar);
    titleLayout->setContentsMargins(14, 6, 14, 6);
    titleLayout->setSpacing(12);

    auto *lblAppTitle = new QLabel("FaceGate Server — 人脸考勤后台管理服务器", titleBar);
    m_lblListenStatus = new QLabel("服务未启动监听", titleBar);
    m_lblModelBadge = new QLabel("YuNet + SFace 128D (未加载)", titleBar);
    m_lblGalleryCount = new QLabel("特征库: 0 人", titleBar);

    titleLayout->addWidget(lblAppTitle);
    titleLayout->addStretch(); // 弹簧把右侧状态信息顶到右端
    titleLayout->addWidget(m_lblListenStatus);
    titleLayout->addWidget(m_lblModelBadge);
    titleLayout->addWidget(m_lblGalleryCount);

    // ==================== 2. 主体内容区（上下 5 : 5 平分） ====================
    auto *contentLayout = new QVBoxLayout();
    contentLayout->setSpacing(12);

    // -------------------- 2.1 上半区：左 8（待办审批） + 右 4（广播 & 模型参数） --------------------
    auto *upperRow = new QHBoxLayout();
    upperRow->setSpacing(12);

    // 左：待办审批队列卡片
    auto *approvalCard = new QFrame(ui->centralwidget);
    approvalCard->setFrameShape(QFrame::Box);

    auto *approvalLayout = new QVBoxLayout(approvalCard);
    approvalLayout->setContentsMargins(12, 10, 12, 10);
    approvalLayout->setSpacing(8);

    auto *lblApprovalTitle = new QLabel("待办审批队列", approvalCard);
    m_approvalTabs = new QTabWidget(approvalCard);

    m_tblRegister = createTable({"申请编号", "姓名", "身份证号", "电话", "住址", "操作"}, m_approvalTabs);
    m_tblLeave = createTable({"申请编号", "工号", "姓名", "类型", "起止日期", "事由", "操作"}, m_approvalTabs);
    m_tblResign = createTable({"申请编号", "工号", "姓名", "预计离职日", "说明", "操作"}, m_approvalTabs);
    m_tblAdvance = createTable({"申请编号", "工号", "姓名", "出差地点", "金额", "用途", "操作"}, m_approvalTabs);

    m_approvalTabs->addTab(m_tblRegister, "入职注册 (0)");
    m_approvalTabs->addTab(m_tblLeave, "请假申请 (0)");
    m_approvalTabs->addTab(m_tblResign, "离职申请 (0)");
    m_approvalTabs->addTab(m_tblAdvance, "出差备用金 (0)");

    approvalLayout->addWidget(lblApprovalTitle);
    approvalLayout->addWidget(m_approvalTabs, 1);

    // 右：上下叠放两张卡片（全员广播 + 模型推理参数）
    auto *upperRightCol = new QVBoxLayout();
    upperRightCol->setSpacing(12);

    // 全员广播卡片
    auto *broadcastCard = new QFrame(ui->centralwidget);
    broadcastCard->setFrameShape(QFrame::Box);

    auto *broadcastLayout = new QVBoxLayout(broadcastCard);
    broadcastLayout->setContentsMargins(12, 10, 12, 10);
    broadcastLayout->setSpacing(8);

    auto *lblBroadcastTitle = new QLabel("全员广播通知", broadcastCard);

    m_txtBroadcast = new QTextEdit(broadcastCard);
    m_txtBroadcast->setPlaceholderText("输入要推送给所有在线员工终端的通知内容...");
    m_txtBroadcast->setFixedHeight(64);

    auto *broadcastActionRow = new QHBoxLayout();
    auto *lblBroadcastHint = new QLabel("推送至全部在线 TCP 客户端", broadcastCard);
    m_btnSendBroadcast = new QPushButton("广播信息", broadcastCard);
    broadcastActionRow->addWidget(lblBroadcastHint);
    broadcastActionRow->addStretch();
    broadcastActionRow->addWidget(m_btnSendBroadcast);

    m_listBroadcastHistory = new QListWidget(broadcastCard);
    m_listBroadcastHistory->addItem("暂无历史广播记录...");

    broadcastLayout->addWidget(lblBroadcastTitle);
    broadcastLayout->addWidget(m_txtBroadcast);
    broadcastLayout->addLayout(broadcastActionRow);
    broadcastLayout->addWidget(m_listBroadcastHistory, 1);

    // 本地模型推理参数卡片
    auto *paramCard = new QFrame(ui->centralwidget);
    paramCard->setFrameShape(QFrame::Box);

    auto *paramLayout = new QVBoxLayout(paramCard);
    paramLayout->setContentsMargins(12, 10, 12, 10);
    paramLayout->setSpacing(8);

    auto *lblParamTitle = new QLabel("本地模型推理参数", paramCard);

    auto *thresholdHeader = new QHBoxLayout();
    auto *lblThName = new QLabel("SFace 余弦阈值", paramCard);
    m_lblThresholdVal = new QLabel("0.40", paramCard);
    thresholdHeader->addWidget(lblThName);
    thresholdHeader->addStretch();
    thresholdHeader->addWidget(m_lblThresholdVal);

    m_sliderThreshold = new QSlider(Qt::Horizontal, paramCard);
    m_sliderThreshold->setRange(30, 60); // 映射 0.30 ~ 0.60
    m_sliderThreshold->setValue(40);

    auto *ruleRow = new QHBoxLayout();
    ruleRow->addWidget(new QLabel("防连刷冷却：60 秒", paramCard));
    ruleRow->addStretch();
    ruleRow->addWidget(new QLabel("迟到界限：09:00", paramCard));

    paramLayout->addWidget(lblParamTitle);
    paramLayout->addLayout(thresholdHeader);
    paramLayout->addWidget(m_sliderThreshold);
    paramLayout->addLayout(ruleRow);

    upperRightCol->addWidget(broadcastCard, 1); // 广播卡片吃掉右上列剩余高度
    upperRightCol->addWidget(paramCard);

    upperRow->addWidget(approvalCard, 8);
    upperRow->addLayout(upperRightCol, 4);

    // -------------------- 2.2 下半区：左 4（考勤日历） + 右 8（员工考勤明细） --------------------
    auto *lowerRow = new QHBoxLayout();
    lowerRow->setSpacing(12);

    // 左：考勤日历卡片
    auto *calCard = new QFrame(ui->centralwidget);
    calCard->setFrameShape(QFrame::Box);

    auto *calLayout = new QVBoxLayout(calCard);
    calLayout->setContentsMargins(12, 10, 12, 10);
    calLayout->setSpacing(8);

    auto *lblCalTitle = new QLabel("考勤日历", calCard);

    m_calendar = new QCalendarWidget(calCard);
    m_calendar->setVerticalHeaderFormat(QCalendarWidget::NoVerticalHeader);

    auto *legendRow = new QHBoxLayout();
    legendRow->setSpacing(12);
    legendRow->addWidget(new QLabel("● 全员正常", calCard));
    legendRow->addWidget(new QLabel("● 含请假/迟到", calCard));
    legendRow->addWidget(new QLabel("● 含缺勤", calCard));
    legendRow->addStretch();

    calLayout->addWidget(lblCalTitle);
    calLayout->addWidget(m_calendar, 1);
    calLayout->addLayout(legendRow);

    // 右：员工档案与当日考勤明细卡片
    auto *empCard = new QFrame(ui->centralwidget);
    empCard->setFrameShape(QFrame::Box);

    auto *empLayout = new QVBoxLayout(empCard);
    empLayout->setContentsMargins(12, 10, 12, 10);
    empLayout->setSpacing(8);

    auto *empHeader = new QHBoxLayout();
    m_lblSelectedDateTitle = new QLabel(
        QString("员工档案与 %1 考勤明细").arg(QDate::currentDate().toString("yyyy-MM-dd")),
        empCard);
    m_lblStatNormal = new QLabel("正常 0", empCard);
    m_lblStatWarning = new QLabel("请假/迟到 0", empCard);
    m_lblStatAbsent = new QLabel("缺勤 0", empCard);

    empHeader->addWidget(m_lblSelectedDateTitle);
    empHeader->addStretch();
    empHeader->addWidget(m_lblStatNormal);
    empHeader->addWidget(m_lblStatWarning);
    empHeader->addWidget(m_lblStatAbsent);

    m_tblEmployees = createTable(
        {"工号", "姓名", "身份证号", "电话", "家庭住址", "人脸特征", "当日考勤(是否缺勤)"},
        empCard);

    empLayout->addLayout(empHeader);
    empLayout->addWidget(m_tblEmployees, 1);

    lowerRow->addWidget(calCard, 4);
    lowerRow->addWidget(empCard, 8);

    // 上下两行按 5 : 5 纵向平分主体空间
    contentLayout->addLayout(upperRow, 5);
    contentLayout->addLayout(lowerRow, 5);

    // 3. 装进根布局
    root->addWidget(titleBar);
    root->addLayout(contentLayout, 1);

    // 滑块数值实时联动显示
    connect(m_sliderThreshold, &QSlider::valueChanged, this, [this](int value) {
        m_lblThresholdVal->setText(QString::number(value / 100.0, 'f', 2));
    });
}

void Server::initDB()
{
    m_db = new DatabaseManager(this);
    // 放在可执行文件同级的 data/facegate.db
    const QString dbPath = QCoreApplication::applicationDirPath() +"/db/facegate.db";

    if (!m_db->open(dbPath)) {
        qWarning() << "数据库打开失败:" << m_db->lastError();
        return;
    }
    // 日历切换日期时，自动刷新右侧员工考勤明细
    connect(m_calendar, &QCalendarWidget::selectionChanged, this, [this]() {
                refreshDailyAttendance(m_calendar->selectedDate());
            });

    // 启动时从数据库恢复界面数据
    refreshBroadcastHistory();
    refreshGalleryCount();
    refreshDailyAttendance(m_calendar->selectedDate());

    // 刷新数据
    refreshApprovalTables();
}

void Server::initFaceEngine()
{
    const QString modelDir = QCoreApplication::applicationDirPath() + "/models";
    const QString yunetPath = modelDir + "/face_detection_yunet_2023mar.onnx";
    const QString sfacePath = modelDir + "/face_recognition_sface_2021dec.onnx";

    if (!m_faceEngine.loadModels(yunetPath, sfacePath)) {
        qWarning() << "人脸模型加载失败:" << m_faceEngine.lastError();
        m_lblModelBadge->setText("模型加载失败");
        return;
    }

    m_lblModelBadge->setText("YuNet + SFace 128D (已就绪)");
}

void Server::initNetwork()
{
    m_tcpServer = new tcpServer(this);

    connect(m_tcpServer, &tcpServer::clientCountChanged,
            this, [this](int) { updateListenStatus(); });

    connect(m_tcpServer, &tcpServer::messageReceived,
            this, &Server::handleClientMessage);

    connect(m_tcpServer, &tcpServer::errorOccurred,
            this, [this](const QString &err) {
                m_lblListenStatus->setText(err);
            });

    // 发送全员广播
    connect(m_btnSendBroadcast, &QPushButton::clicked, this, [this]() {
        const QString text = m_txtBroadcast->toPlainText().trimmed();
        if (text.isEmpty()) {
            return;
        }

        QJsonObject msg;
        msg["type"] = "broadcast";
        msg["text"] = text;
        const int sent = m_tcpServer->broadcastJson(msg);

        if (m_db && m_db->isOpen()) {
            m_db->addBroadcastLog(text, sent);
        }

        if (m_listBroadcastHistory->count() == 1
            && m_listBroadcastHistory->item(0)->text().startsWith("暂无")) {
            m_listBroadcastHistory->clear();
        }
        m_listBroadcastHistory->addItem(
            QString("[%1] (已推送 %2 台) %3")
                .arg(QTime::currentTime().toString("HH:mm:ss"))
                .arg(sent)
                .arg(text));
        m_listBroadcastHistory->scrollToBottom();
        m_txtBroadcast->clear();
    });

    m_tcpServer->startListen(9000);
    updateListenStatus();
}

void Server::updateListenStatus()
{
    if (!m_tcpServer || !m_tcpServer->isListening()) {
        m_lblListenStatus->setText("服务未启动监听");
        return;
    }

    m_lblListenStatus->setText(
        QString("监听中 :%1 · 在线 %2 台")
            .arg(m_tcpServer->serverPort())
            .arg(m_tcpServer->clientCount()));
}

void Server::handleClientMessage(QTcpSocket *client, const QJsonObject &msg)
{
    const QString type = msg.value("type").toString();

    // ==================== 1. 刷脸打卡 / 门禁开锁 ====================
    if (type == "verify_face") {
        const QString action = msg.value("action").toString();
        const QByteArray jpeg = QByteArray::fromBase64(
            msg.value("image").toString().toLatin1());

        QJsonObject ack;
        ack["type"] = "verify_ack";
        ack["action"] = action;

        QByteArray queryFeature;
        if (!m_faceEngine.extractFeature(jpeg, queryFeature)) {
            ack["ok"] = false;
            ack["score"] = 0.0;
            ack["threshold"] = m_sliderThreshold->value() / 100.0;
            ack["message"] = QString("「%1」失败：%2").arg(action, m_faceEngine.lastError());
            m_tcpServer->sendJson(client, ack);
            return;
        }

        const double threshold = m_sliderThreshold->value() / 100.0;
        const auto gallery = (m_db && m_db->isOpen())
                                 ? m_db->loadActiveEmployees()
                                 : QVector<EmployeeRecord>{};
        const FaceMatchResult res = m_faceEngine.matchBest(queryFeature, gallery, threshold);

        ack["score"] = res.score;
        ack["threshold"] = threshold;
        ack["empNo"] = res.empNo;
        ack["name"] = res.name;

        if (!res.matched) {
            ack["ok"] = false;
            ack["message"] = gallery.isEmpty()
                                 ? QString("检测到人脸，但特征库为空，请先录入员工信息")
                                 : QString("「%1」未通过：未匹配到在职员工（最高相似度 %2 < 阈值 %3）")
                                       .arg(action).arg(res.score, 0, 'f', 2).arg(threshold, 0, 'f', 2);
            m_tcpServer->sendJson(client, ack);
            return;
        }

        // ① 60 秒防连刷冷却检查
        const QString coolKey = res.empNo + "_" + action;
        const qint64 nowMs = QDateTime::currentMSecsSinceEpoch();
        if (m_lastVerifyMs.contains(coolKey)) {
            const qint64 elapsedMs = nowMs - m_lastVerifyMs.value(coolKey);
            if (elapsedMs < 60 * 1000) {
                const int remainSec = static_cast<int>((60 * 1000 - elapsedMs + 999) / 1000);
                ack["ok"] = false;
                ack["message"] = QString("%1（%2）60 秒内请勿重复%3（剩余 %4 秒）")
                                     .arg(res.name, res.empNo, action).arg(remainSec);
                m_tcpServer->sendJson(client, ack);
                return;
            }
        }
        m_lastVerifyMs[coolKey] = nowMs;

        // ② 按动作执行考勤写库或门禁放行
        const QDate today = QDate::currentDate();
        const QTime nowTime = QTime::currentTime();
        const QString timeStr = nowTime.toString("HH:mm:ss");
        bool dbOk = true;
        QString resultMsg;

        if (action == "上班打卡") {
            const QString status = (nowTime > QTime(9, 0, 0)) ? "迟到" : "正常";
            dbOk = m_db && m_db->recordClockIn(res.empNo, today, timeStr, status, res.score);
            resultMsg = dbOk
                            ? QString("上班打卡成功：%1 (%2) · %3 [%4]").arg(res.name, res.empNo, timeStr, status)
                            : QString("上班打卡写库失败：%1").arg(m_db ? m_db->lastError() : "数据库未打开");
        } else if (action == "下班打卡") {
            dbOk = m_db && m_db->recordClockOut(res.empNo, today, timeStr, res.score);
            resultMsg = dbOk
                            ? QString("下班打卡成功：%1 (%2) · %3").arg(res.name, res.empNo, timeStr)
                            : QString("下班打卡写库失败：%1").arg(m_db ? m_db->lastError() : "数据库未打开");
        } else {
            // 门禁刷脸开锁
            resultMsg = QString("门禁已开锁，欢迎 %1 (%2)").arg(res.name, res.empNo);
        }

        if (dbOk && m_calendar->selectedDate() == today && action != "门禁刷脸开锁") {
            refreshDailyAttendance(today);
        }

        ack["ok"] = dbOk;
        ack["message"] = resultMsg;
        m_tcpServer->sendJson(client, ack);
        return;
    }

    // ==================== 2. 统一接收 4 类审批申请 ====================
    if (type == "apply_submit") {
        ApprovalRecord rec;
        rec.applyType = msg.value("applyType").toString();
        rec.empNo     = msg.value("empNo").toString().trimmed();
        rec.name      = msg.value("name").toString().trimmed();
        rec.payloadJson = QString::fromUtf8(
            QJsonDocument(msg.value("payload").toObject()).toJson(QJsonDocument::Compact));
        rec.faceImage = QByteArray::fromBase64(
            msg.value("image").toString().toLatin1());

        QJsonObject ack;
        ack["type"] = "apply_ack";
        ack["applyType"] = rec.applyType;

        if (!m_db || !m_db->isOpen()) {
            ack["ok"] = false;
            ack["message"] = "服务端数据库未打开";
            m_tcpServer->sendJson(client, ack);
            return;
        }
        if (rec.name.isEmpty() || (rec.applyType == "register" && rec.faceImage.isEmpty())) {
            ack["ok"] = false;
            ack["message"] = "申请信息不完整（缺少姓名或注册人脸照片）";
            m_tcpServer->sendJson(client, ack);
            return;
        }

        const int applyId = m_db->insertApproval(rec);
        if (applyId <= 0) {
            ack["ok"] = false;
            ack["message"] = "申请写入数据库失败：" + m_db->lastError();
            m_tcpServer->sendJson(client, ack);
            return;
        }

        refreshApprovalTables();

        ack["ok"] = true;
        ack["applyId"] = applyId;
        ack["message"] = QString("申请已提交（编号 #%1），等待管理员审批").arg(applyId);
        m_tcpServer->sendJson(client, ack);
    }
}

void Server::refreshBroadcastHistory()
{
    if (!m_db || !m_db->isOpen()) return;

    const auto logs = m_db->listBroadcastLogs(50);
    if (logs.isEmpty()) return;

    m_listBroadcastHistory->clear();
    // 查出来是倒序（最新在前），倒着插让最旧在上、最新在下
    for (int i = logs.size() - 1; i >= 0; --i) {
        const auto &r = logs[i];
        m_listBroadcastHistory->addItem(
            QString("[%1] (已推送 %2 台) %3").arg(r.createdAt).arg(r.sentCount).arg(r.content));
    }
    m_listBroadcastHistory->scrollToBottom();
}

void Server::refreshGalleryCount()
{
    if (!m_db || !m_db->isOpen()) return;
    m_lblGalleryCount->setText(QString("特征库: %1 人").arg(m_db->activeEmployeeCount()));
}

void Server::refreshDailyAttendance(const QDate &date)
{
    m_lblSelectedDateTitle->setText(
        QString("员工档案与 %1 考勤明细").arg(date.toString("yyyy-MM-dd")));

    if (!m_db || !m_db->isOpen()) return;

    const auto rows = m_db->listDailyAttendance(date);
    m_tblEmployees->setRowCount(rows.size());

    int normal = 0, warning = 0, absent = 0;

    for (int i = 0; i < rows.size(); ++i) {
        const auto &r = rows[i];

        // 组合状态文字，例如 "正常 (08:52 / 18:05)" 或 "缺勤"
        QString statusText = r.status;
        if (!r.clockInTime.isEmpty() || !r.clockOutTime.isEmpty()) {
            statusText += QString(" (%1 / %2)")
            .arg(r.clockInTime.isEmpty() ? "--" : r.clockInTime,
                 r.clockOutTime.isEmpty() ? "--" : r.clockOutTime);
        }

        m_tblEmployees->setItem(i, 0, new QTableWidgetItem(r.empNo));
        m_tblEmployees->setItem(i, 1, new QTableWidgetItem(r.name));
        m_tblEmployees->setItem(i, 2, new QTableWidgetItem(r.idCard));
        m_tblEmployees->setItem(i, 3, new QTableWidgetItem(r.phone));
        m_tblEmployees->setItem(i, 4, new QTableWidgetItem(r.address));
        m_tblEmployees->setItem(i, 5, new QTableWidgetItem(r.hasFeature ? "已录入" : "未录入"));
        m_tblEmployees->setItem(i, 6, new QTableWidgetItem(statusText));

        if (r.status == "正常") ++normal;
        else if (r.status == "缺勤") ++absent;
        else ++warning; // 迟到 / 请假
    }

    m_lblStatNormal->setText(QString("正常 %1").arg(normal));
    m_lblStatWarning->setText(QString("请假/迟到 %1").arg(warning));
    m_lblStatAbsent->setText(QString("缺勤 %1").arg(absent));
}

// 审批内容
QWidget *Server::createActionButtons(const ApprovalRecord &rec)
{
    auto *box = new QWidget();
    auto *lay = new QHBoxLayout(box);
    lay->setContentsMargins(4, 2, 4, 2);
    lay->setSpacing(6);

    auto *btnApprove = new QPushButton("通过", box);
    auto *btnReject  = new QPushButton("驳回", box);

    // 用 QTimer::singleShot(0, ...) 推迟到下一轮事件循环执行，避免在按钮槽内同步销毁按钮本身
    connect(btnApprove, &QPushButton::clicked, this, [this, rec]() {
        QTimer::singleShot(0, this, [this, rec]() { handleApprovalAction(rec, true); });
    });
    connect(btnReject, &QPushButton::clicked, this, [this, rec]() {
        QTimer::singleShot(0, this, [this, rec]() { handleApprovalAction(rec, false); });
    });

    lay->addWidget(btnApprove);
    lay->addWidget(btnReject);
    return box;
}

void Server::refreshApprovalTables()
{
    if (!m_db || !m_db->isOpen()) return;

    auto parsePayload = [](const QString &jsonStr) {
        return QJsonDocument::fromJson(jsonStr.toUtf8()).object();
    };

    // 1. 入职注册：申请编号 | 姓名 | 身份证号 | 电话 | 住址 | 操作
    const auto regList = m_db->listPendingApprovals("register");
    m_tblRegister->setRowCount(regList.size());
    for (int i = 0; i < regList.size(); ++i) {
        const auto &r = regList[i];
        const QJsonObject p = parsePayload(r.payloadJson);
        m_tblRegister->setItem(i, 0, new QTableWidgetItem(QString::number(r.id)));
        m_tblRegister->setItem(i, 1, new QTableWidgetItem(r.name));
        m_tblRegister->setItem(i, 2, new QTableWidgetItem(p.value("idCard").toString()));
        m_tblRegister->setItem(i, 3, new QTableWidgetItem(p.value("phone").toString()));
        m_tblRegister->setItem(i, 4, new QTableWidgetItem(p.value("address").toString()));
        m_tblRegister->setCellWidget(i, 5, createActionButtons(r));
    }
    m_approvalTabs->setTabText(0, QString("入职注册 (%1)").arg(regList.size()));

    // 2. 请假申请：申请编号 | 工号 | 姓名 | 类型 | 起止日期 | 事由 | 操作
    const auto leaveList = m_db->listPendingApprovals("leave");
    m_tblLeave->setRowCount(leaveList.size());
    for (int i = 0; i < leaveList.size(); ++i) {
        const auto &r = leaveList[i];
        const QJsonObject p = parsePayload(r.payloadJson);
        const QString dateRange = p.value("startDate").toString() + " ~ " + p.value("endDate").toString();
        m_tblLeave->setItem(i, 0, new QTableWidgetItem(QString::number(r.id)));
        m_tblLeave->setItem(i, 1, new QTableWidgetItem(r.empNo));
        m_tblLeave->setItem(i, 2, new QTableWidgetItem(r.name));
        m_tblLeave->setItem(i, 3, new QTableWidgetItem(p.value("leaveType").toString()));
        m_tblLeave->setItem(i, 4, new QTableWidgetItem(dateRange));
        m_tblLeave->setItem(i, 5, new QTableWidgetItem(p.value("reason").toString()));
        m_tblLeave->setCellWidget(i, 6, createActionButtons(r));
    }
    m_approvalTabs->setTabText(1, QString("请假申请 (%1)").arg(leaveList.size()));

    // 3. 离职申请：申请编号 | 工号 | 姓名 | 预计离职日 | 说明 | 操作
    const auto resignList = m_db->listPendingApprovals("resign");
    m_tblResign->setRowCount(resignList.size());
    for (int i = 0; i < resignList.size(); ++i) {
        const auto &r = resignList[i];
        const QJsonObject p = parsePayload(r.payloadJson);
        m_tblResign->setItem(i, 0, new QTableWidgetItem(QString::number(r.id)));
        m_tblResign->setItem(i, 1, new QTableWidgetItem(r.empNo));
        m_tblResign->setItem(i, 2, new QTableWidgetItem(r.name));
        m_tblResign->setItem(i, 3, new QTableWidgetItem(p.value("leaveDate").toString()));
        m_tblResign->setItem(i, 4, new QTableWidgetItem(p.value("reason").toString()));
        m_tblResign->setCellWidget(i, 5, createActionButtons(r));
    }
    m_approvalTabs->setTabText(2, QString("离职申请 (%1)").arg(resignList.size()));

    // 4. 出差备用金：申请编号 | 工号 | 姓名 | 出差地点 | 金额 | 用途 | 操作
    const auto advList = m_db->listPendingApprovals("advance");
    m_tblAdvance->setRowCount(advList.size());
    for (int i = 0; i < advList.size(); ++i) {
        const auto &r = advList[i];
        const QJsonObject p = parsePayload(r.payloadJson);
        m_tblAdvance->setItem(i, 0, new QTableWidgetItem(QString::number(r.id)));
        m_tblAdvance->setItem(i, 1, new QTableWidgetItem(r.empNo));
        m_tblAdvance->setItem(i, 2, new QTableWidgetItem(r.name));
        m_tblAdvance->setItem(i, 3, new QTableWidgetItem(p.value("destination").toString()));
        m_tblAdvance->setItem(i, 4, new QTableWidgetItem(QString::number(p.value("amount").toDouble(), 'f', 2)));
        m_tblAdvance->setItem(i, 5, new QTableWidgetItem(p.value("purpose").toString()));
        m_tblAdvance->setCellWidget(i, 6, createActionButtons(r));
    }
    m_approvalTabs->setTabText(3, QString("出差备用金 (%1)").arg(advList.size()));
}

void Server::handleApprovalAction(const ApprovalRecord &rec, bool approve)
{
    if (!m_db || !m_db->isOpen()) return;

    const QJsonObject p = QJsonDocument::fromJson(rec.payloadJson.toUtf8()).object();
    QString empNo = rec.empNo;
    QString notifyMsg;

    if (!approve) {
        m_db->updateApprovalStatus(rec.id, "rejected");
        notifyMsg = QString("申请 #%1（%2）已被管理员驳回").arg(rec.id).arg(rec.name);
    } else if (rec.applyType == "register") {
        // 1. 提取 128D 人脸特征
        QByteArray feature;
        if (!m_faceEngine.extractFeature(rec.faceImage, feature)) {
            QMessageBox::warning(this, "入职审批失败",
                                 "人脸特征提取失败，请驳回并让员工重新拍照：\n" + m_faceEngine.lastError());
            return;
        }
        // 2. 生成工号并入库
        empNo = m_db->nextEmpNo();
        EmployeeRecord emp;
        emp.empNo       = empNo;
        emp.name        = rec.name;
        emp.idCard      = p.value("idCard").toString();
        emp.phone       = p.value("phone").toString();
        emp.address     = p.value("address").toString();
        emp.faceFeature = feature;
        if (!m_db->addEmployee(emp)) {
            QMessageBox::warning(this, "入职审批失败", m_db->lastError());
            return;
        }
        m_db->updateApprovalStatus(rec.id, "approved");
        refreshGalleryCount();
        refreshDailyAttendance(m_calendar->selectedDate());
        notifyMsg = QString("%1 的入职注册已通过，工号 %2，人脸特征已入库").arg(rec.name, empNo);
    } else if (rec.applyType == "leave") {
        const QDate start = QDate::fromString(p.value("startDate").toString(), "yyyy-MM-dd");
        const QDate end   = QDate::fromString(p.value("endDate").toString(), "yyyy-MM-dd");
        if (!m_db->recordLeave(rec.empNo, start, end)) {
            QMessageBox::warning(this, "请假审批失败", "请确认工号是否存在：\n" + m_db->lastError());
            return;
        }
        m_db->updateApprovalStatus(rec.id, "approved");
        refreshDailyAttendance(m_calendar->selectedDate());
        notifyMsg = QString("%1 (%2) 的请假申请已通过").arg(rec.name, rec.empNo);
    } else if (rec.applyType == "resign") {
        if (!m_db->deactivateEmployee(rec.empNo)) {
            QMessageBox::warning(this, "离职审批失败", m_db->lastError());
            return;
        }
        m_db->updateApprovalStatus(rec.id, "approved");
        refreshGalleryCount();
        refreshDailyAttendance(m_calendar->selectedDate());
        notifyMsg = QString("%1 (%2) 的离职申请已通过，门禁与考勤权限已停用").arg(rec.name, rec.empNo);
    } else if (rec.applyType == "advance") {
        m_db->updateApprovalStatus(rec.id, "approved");
        notifyMsg = QString("%1 (%2) 的出差备用金申请（¥%3）已通过")
                        .arg(rec.name, rec.empNo)
                        .arg(p.value("amount").toDouble(), 0, 'f', 2);
    }

    refreshApprovalTables();

    // 推送审批结果给在线终端
    QJsonObject push;
    push["type"] = "approval_result";
    push["applyType"] = rec.applyType;
    push["applyId"] = rec.id;
    push["approved"] = approve;
    push["empNo"] = empNo;
    push["name"] = rec.name;
    push["message"] = notifyMsg;
    m_tcpServer->broadcastJson(push);
}
