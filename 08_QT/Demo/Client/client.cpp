#include "client.h"
#include "ui_client.h"
#include "camera/camera_worker.h"

#include <QButtonGroup>
#include <QFrame>
#include <QHBoxLayout>
#include <QLabel>
#include <QListWidget>
#include <QPushButton>
#include <QTime>
#include <QVBoxLayout>
#include <QTimer>
#include <QComboBox>
#include <QDate>
#include <QDateEdit>
#include <QDialog>
#include <QDialogButtonBox>
#include <QDoubleSpinBox>
#include <QFormLayout>
#include <QLineEdit>
#include <QMessageBox>

Client::Client(QWidget *parent)
    : QMainWindow(parent)
    , ui(new Ui::Client)
{
    ui->setupUi(this);
    setMinimumSize(1020, 680);
    resize(1140, 740);
    buildUi();
    initCamera();
    initConnections();
    initNetwork();
}

Client::~Client()
{
    delete ui;
}

void Client::buildUi()
{
    // 隐藏 .ui 默认携带的菜单栏与状态栏，全部空间交由自定义布局掌控
    if (ui->menubar) {
        ui->menubar->hide();
    }
    if (ui->statusbar) {
        ui->statusbar->hide();
    }

    // 1. 根容器：上中下三层（标题栏 + 广播条 + 主体区）
    auto *root = new QVBoxLayout(ui->centralwidget);
    root->setContentsMargins(12, 12, 12, 12);
    root->setSpacing(10);

    // ==================== 1. 顶部标题栏 ====================
    auto *titleBar = new QFrame(ui->centralwidget);
    titleBar->setFrameShape(QFrame::Box);
    titleBar->setFixedHeight(50);

    auto *titleLayout = new QHBoxLayout(titleBar);
    titleLayout->setContentsMargins(14, 6, 14, 6);
    titleLayout->setSpacing(10);

    auto *lblAppTitle = new QLabel("FaceGate Client — 员工考勤与门禁终端", titleBar);

    m_lblTcpStatus = new QLabel("TCP 未连接", titleBar);

    // 考勤 / 门禁模式切换按钮（用 QButtonGroup 保证互斥选中）
    m_btnAttendanceMode = new QPushButton("考勤模式", titleBar);
    m_btnAttendanceMode->setCheckable(true);
    m_btnAttendanceMode->setChecked(true);

    m_btnAccessMode = new QPushButton("门禁模式", titleBar);
    m_btnAccessMode->setCheckable(true);

    auto *modeGroup = new QButtonGroup(this);
    modeGroup->setExclusive(true);
    modeGroup->addButton(m_btnAttendanceMode);
    modeGroup->addButton(m_btnAccessMode);

    m_lblClock = new QLabel(QTime::currentTime().toString("HH:mm:ss"), titleBar);
    m_lblClock->setMinimumWidth(68);
    m_lblClock->setAlignment(Qt::AlignRight | Qt::AlignVCenter);

    titleLayout->addWidget(lblAppTitle);
    titleLayout->addStretch(); // 弹簧把左右两侧顶到标题栏两头
    titleLayout->addWidget(m_lblTcpStatus);
    titleLayout->addWidget(m_btnAttendanceMode);
    titleLayout->addWidget(m_btnAccessMode);
    titleLayout->addWidget(m_lblClock);

    // ==================== 2. 广播条 ====================
    auto *broadcastBar = new QFrame(ui->centralwidget);
    broadcastBar->setFrameShape(QFrame::Box);
    broadcastBar->setFixedHeight(38);

    auto *broadcastLayout = new QHBoxLayout(broadcastBar);
    broadcastLayout->setContentsMargins(12, 4, 12, 4);
    broadcastLayout->setSpacing(10);

    auto *lblTag = new QLabel("系统广播", broadcastBar);
    m_lblBroadcast = new QLabel("暂无系统广播通知（等待服务端推送）", broadcastBar);

    broadcastLayout->addWidget(lblTag);
    broadcastLayout->addWidget(m_lblBroadcast, 1); // 权重 1：让正文吃掉剩余宽度

    // ==================== 3. 主体区：左右 7 : 5 ====================
    auto *bodyLayout = new QHBoxLayout();
    bodyLayout->setSpacing(14);

    // ---------- 左栏：摄像头卡片(权重1) + 底部三个按钮 ----------
    auto *leftCol = new QVBoxLayout();
    leftCol->setSpacing(12);

    // 3.1 摄像头大卡片（上：顶栏 / 中：视频区 / 下：状态底栏）
    auto *cameraCard = new QFrame(ui->centralwidget);
    cameraCard->setFrameShape(QFrame::Box);

    auto *cameraCardLayout = new QVBoxLayout(cameraCard);
    cameraCardLayout->setContentsMargins(0, 0, 0, 0);
    cameraCardLayout->setSpacing(0);

    // 摄像头顶栏
    auto *camHeader = new QFrame(cameraCard);
    camHeader->setFrameShape(QFrame::Box);
    camHeader->setFixedHeight(38);

    auto *camHeaderLayout = new QHBoxLayout(camHeader);
    camHeaderLayout->setContentsMargins(12, 4, 12, 4);

    m_lblVideoTitle = new QLabel("实时摄像头画面 · 考勤模式", camHeader);
    m_lblDetectorHint = new QLabel("等待摄像头初始化...", camHeader);

    camHeaderLayout->addWidget(m_lblVideoTitle);
    camHeaderLayout->addStretch(); // 弹簧把检测提示顶到最右
    camHeaderLayout->addWidget(m_lblDetectorHint);

    // 中间视频预览区
    // 关键：QSizePolicy::Ignored 防止后续 setPixmap() 把窗口越撑越大且无法缩小
    m_lblVideoPreview = new QLabel("摄像头预览区\n（等待接入画面）", cameraCard);
    m_lblVideoPreview->setAlignment(Qt::AlignCenter);
    m_lblVideoPreview->setMinimumHeight(380);
    m_lblVideoPreview->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Ignored);

    // 摄像头底栏（状态徽章 + 提示语 + 相似度分数）
    auto *camFooter = new QFrame(cameraCard);
    camFooter->setFrameShape(QFrame::Box);
    camFooter->setFixedHeight(40);

    auto *camFooterLayout = new QHBoxLayout(camFooter);
    camFooterLayout->setContentsMargins(12, 4, 12, 4);
    camFooterLayout->setSpacing(10);

    m_lblRecBadge = new QLabel("就绪", camFooter);
    m_lblRecMessage = new QLabel("请面向摄像头，点击下方按钮发起打卡或门禁核验。", camFooter);
    m_lblRecScore = new QLabel("Cosine: -- / 阈值 0.40", camFooter);

    camFooterLayout->addWidget(m_lblRecBadge);
    camFooterLayout->addWidget(m_lblRecMessage, 1); // 权重 1：中间提示语自动拉伸
    camFooterLayout->addWidget(m_lblRecScore);

    cameraCardLayout->addWidget(camHeader);
    cameraCardLayout->addWidget(m_lblVideoPreview, 1); // 权重 1：吃掉卡片剩余高度
    cameraCardLayout->addWidget(camFooter);

    leftCol->addWidget(cameraCard, 1);

    // 3.2 底部三个核验操作按钮（1 : 1 : 1 等宽平分）
    auto *btnRow = new QHBoxLayout();
    btnRow->setSpacing(12);

    m_btnClockIn = new QPushButton("上班打卡", ui->centralwidget);
    m_btnClockIn->setMinimumHeight(56);

    m_btnClockOut = new QPushButton("下班打卡", ui->centralwidget);
    m_btnClockOut->setMinimumHeight(56);

    m_btnGateVerify = new QPushButton("门禁刷脸开锁", ui->centralwidget);
    m_btnGateVerify->setMinimumHeight(56);

    btnRow->addWidget(m_btnClockIn, 1);
    btnRow->addWidget(m_btnClockOut, 1);
    btnRow->addWidget(m_btnGateVerify, 1);

    leftCol->addLayout(btnRow);

    // ---------- 右栏：员工自助业务(自然高度) + 本机操作回执(权重1) ----------
    auto *rightCol = new QVBoxLayout();
    rightCol->setSpacing(12);

    // 3.3 员工自助业务卡片
    auto *serviceCard = new QFrame(ui->centralwidget);
    serviceCard->setFrameShape(QFrame::Box);

    auto *serviceLayout = new QVBoxLayout(serviceCard);
    serviceLayout->setContentsMargins(12, 12, 12, 12);
    serviceLayout->setSpacing(8);

    auto *lblServiceTitle = new QLabel("员工自助业务", serviceCard);

    m_btnRegister = new QPushButton("录入员工信息 (入职注册)", serviceCard);
    m_btnRegister->setMinimumHeight(46);

    m_btnLeave = new QPushButton("请假申请", serviceCard);
    m_btnLeave->setMinimumHeight(38);

    m_btnResign = new QPushButton("离职申请", serviceCard);
    m_btnResign->setMinimumHeight(38);

    m_btnAdvance = new QPushButton("出差备用金申请", serviceCard);
    m_btnAdvance->setMinimumHeight(38);

    serviceLayout->addWidget(lblServiceTitle);
    serviceLayout->addWidget(m_btnRegister);
    serviceLayout->addWidget(m_btnLeave);
    serviceLayout->addWidget(m_btnResign);
    serviceLayout->addWidget(m_btnAdvance);

    rightCol->addWidget(serviceCard);

    // 3.4 本机操作回执卡片
    auto *logCard = new QFrame(ui->centralwidget);
    logCard->setFrameShape(QFrame::Box);

    auto *logLayout = new QVBoxLayout(logCard);
    logLayout->setContentsMargins(12, 12, 12, 12);
    logLayout->setSpacing(8);

    auto *lblLogTitle = new QLabel("本机操作回执", logCard);
    m_listLogs = new QListWidget(logCard);
    m_listLogs->addItem("界面布局就绪，等待接入摄像头与拍照功能...");

    logLayout->addWidget(lblLogTitle);
    logLayout->addWidget(m_listLogs, 1); // 权重 1：列表填满卡片剩余高度

    rightCol->addWidget(logCard, 1); // 权重 1：回执卡片吃掉右栏剩余高度

    bodyLayout->addLayout(leftCol, 7);
    bodyLayout->addLayout(rightCol, 5);

    // 4. 全部装进根布局
    root->addWidget(titleBar);
    root->addWidget(broadcastBar);
    root->addLayout(bodyLayout, 1);


    // 时钟每秒刷新：启动前先主动调用一次 updateClock()，避免窗口刚显示的前 1 秒时钟为空
    m_clockTimer = new QTimer(this);
    connect(m_clockTimer, &QTimer::timeout, this, &Client::updateClock);
    m_clockTimer->start(1000);
    updateClock();
}

// 刷新时钟
void Client::updateClock()
{
    m_lblClock->setText(QTime::currentTime().toString(QStringLiteral("HH:mm:ss")));
}

void Client::initCamera()
{
    m_cameraWorker = new CameraWorker(this);

    connect(m_cameraWorker, &CameraWorker::frameReady,
            this, [this](const QImage &frame) {
                // buildUi() 里已对 m_lblVideoPreview 设置了 QSizePolicy::Ignored，
                // 这里按预览区当前尺寸等比缩放即可，不会把窗口撑大
                const QPixmap pix = QPixmap::fromImage(frame).scaled(
                    m_lblVideoPreview->size(),
                    Qt::KeepAspectRatio,
                    Qt::SmoothTransformation);
                m_lblVideoPreview->setPixmap(pix);
            });

    connect(m_cameraWorker, &CameraWorker::statusChanged,
            this, [this](const QString &msg) {
                m_lblDetectorHint->setText(msg);
                appendLog(msg);
            });

    connect(m_cameraWorker, &CameraWorker::errorOccurred,
            this, [this](const QString &err) {
                m_lblDetectorHint->setText(err);
                m_lblVideoPreview->setText(err);
                appendLog("[Error]" + err, true);
            });

    m_cameraWorker->start();
}

void Client::appendLog(const QString &msg, bool isError)
{
    const QString line = QString("[%1] %2")
    .arg(QTime::currentTime().toString("HH:mm:ss"), msg);

    auto *item = new QListWidgetItem(line);
    if (isError) {
        item->setForeground(Qt::red); // 错误信息标红，更醒目
    }
    m_listLogs->addItem(item);

    // 限制最多保留 200 条，防止长时间挂机内存一直涨
    while (m_listLogs->count() > 200) {
        delete m_listLogs->takeItem(0);
    }

    // 自动滚动到最新一条
    m_listLogs->scrollToBottom();
}

void Client::initConnections()
{
    // 模式选择
    connect(m_btnAttendanceMode, &QPushButton::toggled,
            this, [this](bool checked) {
                applyMode(checked ? Mode::Attendance : Mode::AccessGate);
            });
    // 模式点击, 核验工作
    connect(m_btnClockIn, &QPushButton::clicked, this, [this]() {
        handleCaptureAction("上班打卡");
    });
    connect(m_btnClockOut, &QPushButton::clicked, this, [this]() {
        handleCaptureAction("下班打卡");
    });
    connect(m_btnGateVerify, &QPushButton::clicked, this, [this]() {
        handleCaptureAction("门禁刷脸开锁");
    });

    connect(m_btnRegister, &QPushButton::clicked, this, &Client::onRegisterClicked);
    connect(m_btnLeave,    &QPushButton::clicked, this, &Client::onLeaveClicked);
    connect(m_btnResign,   &QPushButton::clicked, this, &Client::onResignClicked);
    connect(m_btnAdvance,  &QPushButton::clicked, this, &Client::onAdvanceClicked);

    // 启动时同步一次默认状态
    applyMode(Mode::Attendance);

}

void Client::applyMode(Mode mode)
{
    m_mode = mode;
    switch (mode) {
    case Mode::Attendance:
        m_lblVideoTitle->setText("实时摄像头画面 · 考勤模式");
        m_lblRecMessage->setText("请面向摄像头，点击下方按钮进行上下班打卡。");
        m_btnClockIn->setEnabled(true);
        m_btnClockOut->setEnabled(true);
        m_btnGateVerify->setEnabled(false);
        appendLog("切换到考勤模式");
        break;

    case Mode::AccessGate:
        m_lblVideoTitle->setText("实时摄像头画面 · 门禁模式");
        m_lblRecMessage->setText("请面向摄像头，点击下方按钮进行门禁刷脸开锁。");
        m_btnClockIn->setEnabled(false);
        m_btnClockOut->setEnabled(false);
        m_btnGateVerify->setEnabled(true);
        appendLog("切换到门禁模式");
        break;
    }
}

void Client::handleCaptureAction(const QString &msg)
{
    if (!m_cameraWorker || !m_cameraWorker->isRunning()) {
        appendLog(msg + "失败：摄像头未启动", true);
        return;
    }

    const QByteArray jpeg = m_cameraWorker->captureJpeg();
    if (jpeg.isEmpty()) {
        appendLog(msg + "失败：尚未获取到有效画面", true);
        return;
    }

    const double kb = jpeg.size() / 1024.0;
    appendLog(QString("%1：已抓拍画面，JPEG 大小 %2 KB")
                  .arg(msg)
                  .arg(kb, 0, 'f', 1));

    // 将抓拍截图以 Base64 放进 JSON，通过 TCP 发给服务端做人脸识别验证
    QJsonObject req;
    req["type"] = "verify_face";
    req["action"] = msg;
    req["image"] = QString::fromLatin1(jpeg.toBase64());

    if (!m_tcpClient || !m_tcpClient->sendJson(req)) {
        appendLog(msg + "上传失败：TCP 未连接服务端", true);
        m_lblRecBadge->setText("未连接");
        m_lblRecMessage->setText("未连接到服务端，请等待连接恢复后重试。");
        return;
    }

    m_lblRecBadge->setText("核验中");
    m_lblRecMessage->setText(QString("已发送「%1」照片，等待服务端返回识别结果...").arg(msg));
}

void Client::initNetwork()
{
    m_tcpClient = new tcpClient(this);

    connect(m_tcpClient, &tcpClient::connected, this, [this]() {
        m_lblTcpStatus->setText("TCP 已连接");
        appendLog("已连接到服务端 127.0.0.1:9000");
    });

    connect(m_tcpClient, &tcpClient::disconnected, this, [this]() {
        m_lblTcpStatus->setText("TCP 未连接");
        appendLog("与服务端断开连接，等待自动重连...", true);
    });

    connect(m_tcpClient, &tcpClient::errorOccurred, this, [this](const QString &err) {
        appendLog("网络异常：" + err, true);
    });

    connect(m_tcpClient, &tcpClient::messageReceived,
            this, &Client::handleServerMessage);

    m_tcpClient->connectToServer("127.0.0.1", 9000);
}

void Client::handleServerMessage(const QJsonObject &msg)
{
    const QString type = msg.value("type").toString();

    if (type == "broadcast") {
        const QString text = msg.value("text").toString();
        m_lblBroadcast->setText(text);
        appendLog("[系统广播] " + text);
    } else if (type == "verify_ack") {
        const bool ok = msg.value("ok").toBool();
        const QString message = msg.value("message").toString();
        const double score = msg.value("score").toDouble(-1.0);
        const double threshold = msg.value("threshold").toDouble(0.40);

        m_lblRecBadge->setText(ok ? "通过" : "未通过");
        m_lblRecMessage->setText(message);
        if (score >= 0.0) {
            m_lblRecScore->setText(QString("Cosine: %1 / 阈值 %2")
                                       .arg(score, 0, 'f', 2)
                                       .arg(threshold, 0, 'f', 2));
        }
        appendLog("[核验回执] " + message, !ok);
    } else if (type == "apply_ack") {
        const bool ok = msg.value("ok").toBool();
        appendLog("[申请回执] " + msg.value("message").toString(), !ok);
    } else if (type == "approval_result") {
        const bool approved = msg.value("approved").toBool();
        appendLog("[审批结果] " + msg.value("message").toString(), !approved);
    }
}

void Client::sendApply(const QString &applyType, const QString &empNo, const QString &name,
                       const QJsonObject &payload, const QByteArray &jpeg)
{
    QJsonObject req;
    req["type"] = "apply_submit";
    req["applyType"] = applyType;
    req["empNo"] = empNo;
    req["name"] = name;
    req["payload"] = payload;
    if (!jpeg.isEmpty()) {
        req["image"] = QString::fromLatin1(jpeg.toBase64());
    }

    if (!m_tcpClient || !m_tcpClient->sendJson(req)) {
        appendLog("申请提交失败：TCP 未连接服务端", true);
        QMessageBox::warning(this, "提交失败", "未连接到服务端，请稍后重试。");
        return;
    }
    appendLog(QString("已提交「%1」申请，等待服务端确认...").arg(applyType));
}

// 功能弹窗
void Client::onRegisterClicked()
{
    if (!m_cameraWorker || !m_cameraWorker->isRunning()) {
        QMessageBox::warning(this, "无法录入", "摄像头未启动，无法抓拍人脸照片。");
        return;
    }

    QByteArray jpeg = m_cameraWorker->captureJpeg();
    if (jpeg.isEmpty()) {
        QMessageBox::warning(this, "无法录入", "尚未获取到摄像头画面，请稍后再试。");
        return;
    }

    QDialog dlg(this);
    dlg.setWindowTitle("录入员工信息（入职注册）");
    dlg.setMinimumWidth(380);

    auto *root = new QVBoxLayout(&dlg);
    auto *lblPreview = new QLabel(&dlg);
    lblPreview->setFixedHeight(180);
    lblPreview->setAlignment(Qt::AlignCenter);

    auto showPreview = [&](const QByteArray &bytes) {
        QImage img;
        img.loadFromData(bytes, "JPEG");
        lblPreview->setPixmap(QPixmap::fromImage(img).scaled(
            320, 180, Qt::KeepAspectRatio, Qt::SmoothTransformation));
    };
    showPreview(jpeg);

    auto *btnRetake = new QPushButton("重新抓拍人脸", &dlg);
    connect(btnRetake, &QPushButton::clicked, &dlg, [&]() {
        const QByteArray fresh = m_cameraWorker->captureJpeg();
        if (!fresh.isEmpty()) {
            jpeg = fresh;
            showPreview(jpeg);
        }
    });

    auto *form = new QFormLayout();
    auto *edName    = new QLineEdit(&dlg);
    auto *edIdCard  = new QLineEdit(&dlg);
    auto *edPhone   = new QLineEdit(&dlg);
    auto *edAddress = new QLineEdit(&dlg);
    form->addRow("姓名*：", edName);
    form->addRow("身份证号：", edIdCard);
    form->addRow("电话：", edPhone);
    form->addRow("家庭住址：", edAddress);

    auto *btns = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, &dlg);
    connect(btns, &QDialogButtonBox::accepted, &dlg, [&]() {
        if (edName->text().trimmed().isEmpty()) {
            QMessageBox::warning(&dlg, "提示", "请填写员工姓名。");
            return;
        }
        dlg.accept();
    });
    connect(btns, &QDialogButtonBox::rejected, &dlg, &QDialog::reject);

    root->addWidget(lblPreview);
    root->addWidget(btnRetake);
    root->addLayout(form);
    root->addWidget(btns);

    if (dlg.exec() == QDialog::Accepted) {
        QJsonObject payload;
        payload["idCard"]  = edIdCard->text().trimmed();
        payload["phone"]   = edPhone->text().trimmed();
        payload["address"] = edAddress->text().trimmed();
        sendApply("register", "", edName->text().trimmed(), payload, jpeg);
    }
}

void Client::onLeaveClicked()
{
    QDialog dlg(this);
    dlg.setWindowTitle("请假申请");
    dlg.setMinimumWidth(340);

    auto *root = new QVBoxLayout(&dlg);
    auto *form = new QFormLayout();
    auto *edEmpNo  = new QLineEdit(&dlg);
    auto *edName   = new QLineEdit(&dlg);
    auto *cbType   = new QComboBox(&dlg);
    cbType->addItems({"事假", "病假", "年假"});
    auto *deStart  = new QDateEdit(QDate::currentDate(), &dlg);
    auto *deEnd    = new QDateEdit(QDate::currentDate(), &dlg);
    deStart->setCalendarPopup(true);
    deEnd->setCalendarPopup(true);
    auto *edReason = new QLineEdit(&dlg);

    form->addRow("工号*：", edEmpNo);
    form->addRow("姓名*：", edName);
    form->addRow("请假类型：", cbType);
    form->addRow("开始日期：", deStart);
    form->addRow("结束日期：", deEnd);
    form->addRow("事由：", edReason);

    auto *btns = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, &dlg);
    connect(btns, &QDialogButtonBox::accepted, &dlg, [&]() {
        if (edEmpNo->text().trimmed().isEmpty() || edName->text().trimmed().isEmpty()) {
            QMessageBox::warning(&dlg, "提示", "请填写工号和姓名。");
            return;
        }
        if (deEnd->date() < deStart->date()) {
            QMessageBox::warning(&dlg, "提示", "结束日期不能早于开始日期。");
            return;
        }
        dlg.accept();
    });
    connect(btns, &QDialogButtonBox::rejected, &dlg, &QDialog::reject);

    root->addLayout(form);
    root->addWidget(btns);

    if (dlg.exec() == QDialog::Accepted) {
        QJsonObject payload;
        payload["leaveType"] = cbType->currentText();
        payload["startDate"] = deStart->date().toString("yyyy-MM-dd");
        payload["endDate"]   = deEnd->date().toString("yyyy-MM-dd");
        payload["reason"]    = edReason->text().trimmed();
        sendApply("leave", edEmpNo->text().trimmed(), edName->text().trimmed(), payload);
    }
}

void Client::onResignClicked()
{
    QDialog dlg(this);
    dlg.setWindowTitle("离职申请");
    dlg.setMinimumWidth(340);

    auto *root = new QVBoxLayout(&dlg);
    auto *form = new QFormLayout();
    auto *edEmpNo  = new QLineEdit(&dlg);
    auto *edName   = new QLineEdit(&dlg);
    auto *deLeave  = new QDateEdit(QDate::currentDate().addDays(30), &dlg);
    deLeave->setCalendarPopup(true);
    auto *edReason = new QLineEdit(&dlg);

    form->addRow("工号*：", edEmpNo);
    form->addRow("姓名*：", edName);
    form->addRow("预计离职日：", deLeave);
    form->addRow("说明：", edReason);

    auto *btns = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, &dlg);
    connect(btns, &QDialogButtonBox::accepted, &dlg, [&]() {
        if (edEmpNo->text().trimmed().isEmpty() || edName->text().trimmed().isEmpty()) {
            QMessageBox::warning(&dlg, "提示", "请填写工号和姓名。");
            return;
        }
        dlg.accept();
    });
    connect(btns, &QDialogButtonBox::rejected, &dlg, &QDialog::reject);

    root->addLayout(form);
    root->addWidget(btns);

    if (dlg.exec() == QDialog::Accepted) {
        QJsonObject payload;
        payload["leaveDate"] = deLeave->date().toString("yyyy-MM-dd");
        payload["reason"]    = edReason->text().trimmed();
        sendApply("resign", edEmpNo->text().trimmed(), edName->text().trimmed(), payload);
    }
}

void Client::onAdvanceClicked()
{
    QDialog dlg(this);
    dlg.setWindowTitle("出差备用金申请");
    dlg.setMinimumWidth(340);

    auto *root = new QVBoxLayout(&dlg);
    auto *form = new QFormLayout();
    auto *edEmpNo   = new QLineEdit(&dlg);
    auto *edName    = new QLineEdit(&dlg);
    auto *edDest    = new QLineEdit(&dlg);
    auto *sbAmount  = new QDoubleSpinBox(&dlg);
    sbAmount->setRange(1.0, 100000.0);
    sbAmount->setDecimals(2);
    sbAmount->setValue(500.0);
    auto *edPurpose = new QLineEdit(&dlg);

    form->addRow("工号*：", edEmpNo);
    form->addRow("姓名*：", edName);
    form->addRow("出差地点*：", edDest);
    form->addRow("申请金额(元)：", sbAmount);
    form->addRow("用途：", edPurpose);

    auto *btns = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, &dlg);
    connect(btns, &QDialogButtonBox::accepted, &dlg, [&]() {
        if (edEmpNo->text().trimmed().isEmpty()
            || edName->text().trimmed().isEmpty()
            || edDest->text().trimmed().isEmpty()) {
            QMessageBox::warning(&dlg, "提示", "请填写工号、姓名和出差地点。");
            return;
        }
        dlg.accept();
    });
    connect(btns, &QDialogButtonBox::rejected, &dlg, &QDialog::reject);

    root->addLayout(form);
    root->addWidget(btns);

    if (dlg.exec() == QDialog::Accepted) {
        QJsonObject payload;
        payload["destination"] = edDest->text().trimmed();
        payload["amount"]      = sbAmount->value();
        payload["purpose"]     = edPurpose->text().trimmed();
        sendApply("advance", edEmpNo->text().trimmed(), edName->text().trimmed(), payload);
    }
}
