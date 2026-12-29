#include "client.h"
#include "ui_client.h"

#include <QButtonGroup>
#include <QFrame>
#include <QHBoxLayout>
#include <QLabel>
#include <QListWidget>
#include <QPushButton>
#include <QTime>
#include <QVBoxLayout>

Client::Client(QWidget *parent)
    : QMainWindow(parent)
    , ui(new Ui::Client)
{
    ui->setupUi(this);
    setMinimumSize(1020, 680);
    resize(1140, 740);
    buildUi();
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

    m_lblVideoTitle = new QLabel("实时摄像头画面 · 考勤模式 (640×480)", camHeader);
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
}
