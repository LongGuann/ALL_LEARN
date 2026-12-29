#include "server.h"
#include "ui_server.h"

#include <QAbstractItemView>
#include <QCalendarWidget>
#include <QDate>
#include <QFrame>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QLabel>
#include <QListWidget>
#include <QPushButton>
#include <QSlider>
#include <QTabWidget>
#include <QTableWidget>
#include <QTextEdit>
#include <QVBoxLayout>

Server::Server(QWidget *parent)
    : QMainWindow(parent)
    , ui(new Ui::Server)
{
    ui->setupUi(this);
    setMinimumSize(1120, 740);
    resize(1240, 820);
    buildUi();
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
    auto *lblModelBadge = new QLabel("YuNet + SFace 128D", titleBar);
    m_lblGalleryCount = new QLabel("特征库: 0 人", titleBar);

    titleLayout->addWidget(lblAppTitle);
    titleLayout->addStretch(); // 弹簧把右侧状态信息顶到右端
    titleLayout->addWidget(m_lblListenStatus);
    titleLayout->addWidget(lblModelBadge);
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
}
