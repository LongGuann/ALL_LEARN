/**
 * @file client_window.cpp
 * @brief FaceGate 客户端主窗口（ClientWindow）的实现文件
 *
 * 【核心 Qt6 / Linux 机制全景说明】
 * 1. 无边框圆角窗口：同时设置 Qt::FramelessWindowHint 与 Qt::WA_TranslucentBackground，
 *    使顶层窗口透明，再在内部放置 QFrame(#rootFrame) 绘制 QSS 圆角背景；窗口最大化时通过
 *    changeEvent 切换 dynamic property "maximized" + unpolish/polish 取消圆角贴合屏幕。
 * 2. Wayland / X11 原生边缘缩放：在窗口与根容器开启 setMouseTracking(true)，mouseMoveEvent
 *    动态切换鼠标形状，mousePressEvent 调用 QWindow::startSystemResize(edges) 交由合成器处理。
 * 3. 双行富内容按钮与鼠标穿透：createActionButton/createServiceButton 在 QPushButton 内部嵌套
 *    布局与 QLabel，并为每个子 QLabel 设置 WA_TransparentForMouseEvents，避免文字吞掉鼠标事件。
 * 4. 实时视频 HiDPI 居中裁剪：QLabel 使用 QSizePolicy::Ignored 防止 setPixmap 撑大窗口后无法缩小，
 *    渲染时按 DPR 计算物理像素并以 KeepAspectRatioByExpanding 居中裁切，清晰且无黑边不变形。
 * 5. 反馈防闪烁保持机制（m_resultHoldTimer）：CameraWorker 高频发射 faceStatusChanged，
 *    当出现打卡结果、拦截提示或服务端回执时启动 4.5s 单次定时器，期间暂停用常规检测提示覆盖底栏。
 */

#include "ui/client_window.h"
#include "ui_client_window.h"

#include "common/app_config.h"

#include <QEvent>
#include <QFile>
#include <QFileDialog>
#include <QFrame>
#include <QHBoxLayout>
#include <QLabel>
#include <QListWidget>
#include <QMessageBox>
#include <QMouseEvent>
#include <QPixmap>
#include <QPushButton>
#include <QStyle>
#include <QTime>
#include <QTimer>
#include <QVBoxLayout>
#include <QWindow>

// 匿名命名空间：仅在本编译单元内可见（内部链接），存放窗口局部常量与重复 UI 构造辅助函数
namespace {
constexpr int kResizeMargin = 6;       ///< 无边框窗口四周可触发边缘缩放的鼠标热区宽度（像素）
constexpr int kFeedbackHoldMs = 4500;  ///< 重要核验结果/错误提示在底部反馈栏的保持时长（毫秒）
/**
 * @brief 创建底部双行文字核验主操作按钮（主标题 + 副标题说明）
 * @param title      按钮主标题（如“上班打卡”）
 * @param subtitle   按钮下方说明小字（如“抓拍 → TCP → SFace 1:N”）
 * @param objectName 初始 QSS 对象名（"actionPrimaryBtn" 或 "actionSecondaryBtn"）
 * @param parent     父控件指针
 * @return 构建好的 QPushButton 指针
 *
 * 【设计说明】
 * 原生 QPushButton 只能显示单一样式文本，通过在按钮内嵌 QVBoxLayout + 两个 QLabel 实现双行排版；
 * 给两个 QLabel 标记自定义属性 role("title"/"sub")，方便后续 setActionButtonPrimary() 动态换肤，
 * 同时设置 WA_TransparentForMouseEvents 让鼠标悬停与点击事件穿透到外层按钮，确保 hover/pressed 态正常。
 */
QPushButton *createActionButton(const QString &title,
                                const QString &subtitle,
                                const QString &objectName,
                                QWidget *parent)
{
    auto *btn = new QPushButton(parent);
    btn->setObjectName(objectName);
    btn->setCursor(Qt::PointingHandCursor);
    btn->setMinimumHeight(66);

    auto *layout = new QVBoxLayout(btn);
    layout->setContentsMargins(10, 10, 10, 10);
    layout->setSpacing(3);
    layout->setAlignment(Qt::AlignCenter);

    const bool isPrimary = (objectName == QStringLiteral("actionPrimaryBtn"));

    auto *lblTitle = new QLabel(title, btn);
    lblTitle->setObjectName(isPrimary ? QStringLiteral("actionPrimaryTitle")
                                      : QStringLiteral("actionTitle"));
    lblTitle->setProperty("role", QStringLiteral("title"));
    lblTitle->setAlignment(Qt::AlignCenter);
    lblTitle->setAttribute(Qt::WA_TransparentForMouseEvents);

    auto *lblSub = new QLabel(subtitle, btn);
    lblSub->setObjectName(isPrimary ? QStringLiteral("actionPrimarySub")
                                    : QStringLiteral("actionSub"));
    lblSub->setProperty("role", QStringLiteral("sub"));
    lblSub->setAlignment(Qt::AlignCenter);
    lblSub->setAttribute(Qt::WA_TransparentForMouseEvents);

    layout->addWidget(lblTitle);
    layout->addWidget(lblSub);
    return btn;
}

/**
 * @brief 创建右侧「员工自助业务」入口按钮（支持高亮主推卡片式与普通列表行式两种形态）
 * @param leftText  左侧主标题文案
 * @param rightText 当 featured=true 时作副标题，featured=false 时作右侧引导提示文案
 * @param featured  true 表示大号重点推荐样式（用于入职注册，带“打开弹窗”徽章）；false 表示常规条状入口
 * @param parent    父控件指针
 * @return 构建好的 QPushButton 指针
 */
QPushButton *createServiceButton(const QString &leftText,
                                 const QString &rightText,
                                 bool featured,
                                 QWidget *parent)
{
    auto *btn = new QPushButton(parent);
    btn->setObjectName(featured ? QStringLiteral("serviceFeaturedBtn") : QStringLiteral("serviceItemBtn"));
    btn->setCursor(Qt::PointingHandCursor);
    btn->setMinimumHeight(featured ? 62 : 44);

    auto *layout = new QHBoxLayout(btn);
    layout->setContentsMargins(14, 10, 14, 10);
    layout->setSpacing(8);

    if (featured) {
        // 重点推荐卡片形态：左侧上下两行标题/描述，右侧附带主色胶囊徽章
        auto *leftCol = new QVBoxLayout();
        leftCol->setSpacing(2);
        auto *lblMain = new QLabel(leftText, btn);
        lblMain->setObjectName(QStringLiteral("serviceTitle"));
        lblMain->setAttribute(Qt::WA_TransparentForMouseEvents);

        auto *lblSub = new QLabel(rightText, btn);
        lblSub->setObjectName(QStringLiteral("mutedLabel"));
        lblSub->setAttribute(Qt::WA_TransparentForMouseEvents);

        leftCol->addWidget(lblMain);
        leftCol->addWidget(lblSub);
        layout->addLayout(leftCol, 1);

        auto *lblBadge = new QLabel(QStringLiteral("打开弹窗"), btn);
        lblBadge->setObjectName(QStringLiteral("primaryTag"));
        lblBadge->setAttribute(Qt::WA_TransparentForMouseEvents);
        layout->addWidget(lblBadge, 0, Qt::AlignVCenter);
    } else {
        // 常规入口行形态：左对齐业务名称 + 弹性留白 + 右对齐灰色提示箭头
        auto *lblLeft = new QLabel(leftText, btn);
        lblLeft->setObjectName(QStringLiteral("serviceTitle"));
        lblLeft->setAttribute(Qt::WA_TransparentForMouseEvents);

        auto *lblRight = new QLabel(rightText, btn);
        lblRight->setObjectName(QStringLiteral("mutedLabel"));
        lblRight->setAttribute(Qt::WA_TransparentForMouseEvents);

        layout->addWidget(lblLeft);
        layout->addStretch();
        layout->addWidget(lblRight);
    }
    return btn;
}

/**
 * @brief 将服务端回执中的英文申请类型代码映射为中文展示名称
 * @param reqType 服务端协议字段 req_type（REGISTER / LEAVE / RESIGN / ADVANCE）
 * @return 对应的中文业务名称；未知类型则原样返回便于排错
 */
QString reqTypeDisplayName(const QString &reqType)
{
    if (reqType == QStringLiteral("REGISTER")) return QStringLiteral("入职注册");
    if (reqType == QStringLiteral("LEAVE")) return QStringLiteral("请假申请");
    if (reqType == QStringLiteral("RESIGN")) return QStringLiteral("离职申请");
    if (reqType == QStringLiteral("ADVANCE")) return QStringLiteral("出差备用金");
    return reqType;
}
} // namespace

/**
 * @brief 构造客户端主窗口并按依赖顺序完成界面、主题、视觉与网络初始化
 */
ClientWindow::ClientWindow(QWidget *parent)
    : QMainWindow(parent)
    , ui(new Ui::ClientWindow)
    , m_resultHoldTimer(new QTimer(this))
{
    ui->setupUi(this);

    // 单次触发保持定时器：收到重要结果时启动，4.5 秒后自动停止恢复显示实时人脸检测提示
    m_resultHoldTimer->setSingleShot(true);
    m_resultHoldTimer->setInterval(kFeedbackHoldMs);

    // Linux 友好的无边框圆角窗口配置：
    // 1. FramelessWindowHint 隐藏系统原生标题栏与边框；
    // 2. WA_TranslucentBackground 使窗口四角区域真正透明，配合内部 m_rootFrame 实现平滑圆角；
    // 3. setMouseTracking(true) 允许不按鼠标键时也能收到 mouseMoveEvent，从而及时变换边缘缩放光标。
    setWindowFlags(Qt::FramelessWindowHint | Qt::Window);
    setAttribute(Qt::WA_TranslucentBackground, true);
    setMouseTracking(true);
    setMinimumSize(1020, 680);
    resize(1140, 740);

    buildUi();
    applyTheme(false); // 默认亮色主题，可点击标题栏按钮一键切暗色
    initCamera();      // 开启客户端即加载 YuNet 并点亮默认摄像头
    initNetwork();     // 自动连接后台 TCP 服务端并开启心跳与断线重连
}

/**
 * @brief 析构主窗口：释放 Qt Designer 生成的 Ui::ClientWindow 实例
 */
ClientWindow::~ClientWindow()
{
    delete ui;
}

/**
 * @brief 构建完整客户端无边框界面树，并绑定标题栏、核验按钮及自助业务按钮信号
 */
void ClientWindow::buildUi()
{
    // 隐藏 .ui 默认携带的菜单栏与状态栏，全部空间交由自定义布局掌控
    if (ui->menubar) {
        ui->menubar->hide();
    }
    if (ui->statusbar) {
        ui->statusbar->hide();
    }

    // 顶层透明窗口内嵌 m_rootFrame 作为真正的视觉背景承载层（负责圆角、描边与底色）
    auto *outerLayout = new QVBoxLayout(ui->centralwidget);
    outerLayout->setContentsMargins(0, 0, 0, 0);
    outerLayout->setSpacing(0);

    m_rootFrame = new QFrame(ui->centralwidget);
    m_rootFrame->setObjectName(QStringLiteral("rootFrame"));
    m_rootFrame->setProperty("maximized", false); // 供 QSS [maximized="true"] 切换直角/圆角
    m_rootFrame->setMouseTracking(true);          // 透传悬停移动以配合主窗口边缘缩放命中检测
    outerLayout->addWidget(m_rootFrame);

    auto *rootLayout = new QVBoxLayout(m_rootFrame);
    rootLayout->setContentsMargins(0, 0, 0, 0);
    rootLayout->setSpacing(0);

    // 1. 顶部自定义标题栏
    m_titleBar = new ClientTitleBar(m_rootFrame);
    rootLayout->addWidget(m_titleBar);

    connect(m_titleBar, &ClientTitleBar::themeToggleRequested, this, &ClientWindow::onToggleTheme);
    connect(m_titleBar, &ClientTitleBar::modeChanged, this, &ClientWindow::onModeChanged);

    // 2. 系统广播栏（展示服务端管理端下发的实时公告）
    auto *broadcastBar = new QFrame(m_rootFrame);
    broadcastBar->setObjectName(QStringLiteral("broadcastBar"));
    broadcastBar->setFixedHeight(38);
    auto *broadcastLayout = new QHBoxLayout(broadcastBar);
    broadcastLayout->setContentsMargins(16, 4, 16, 4);
    broadcastLayout->setSpacing(10);

    auto *lblBroadcastTag = new QLabel(QStringLiteral("系统广播"), broadcastBar);
    lblBroadcastTag->setObjectName(QStringLiteral("primaryTag"));

    m_lblBroadcast = new QLabel(QStringLiteral("暂无系统广播通知（等待服务端推送）"), broadcastBar);
    m_lblBroadcast->setObjectName(QStringLiteral("broadcastText"));

    broadcastLayout->addWidget(lblBroadcastTag);
    broadcastLayout->addWidget(m_lblBroadcast, 1);
    rootLayout->addWidget(broadcastBar);

    // 3. 主体两栏（左 7 : 右 5 黄金比例分工：左核验交互，右自助业务与日志回执）
    auto *bodyWidget = new QWidget(m_rootFrame);
    auto *bodyLayout = new QHBoxLayout(bodyWidget);
    bodyLayout->setContentsMargins(16, 16, 16, 16);
    bodyLayout->setSpacing(16);

    // --- 左侧：摄像头卡片 + 底部三个主操作按钮 ---
    auto *leftCol = new QVBoxLayout();
    leftCol->setSpacing(14);

    auto *cameraCard = new QFrame(bodyWidget);
    cameraCard->setObjectName(QStringLiteral("panelCard"));
    auto *cameraCardLayout = new QVBoxLayout(cameraCard);
    cameraCardLayout->setContentsMargins(0, 0, 0, 0);
    cameraCardLayout->setSpacing(0);

    // 摄像头卡片顶栏：左侧模式标题 + 右侧 YuNet 实时质检简报
    auto *camHeader = new QFrame(cameraCard);
    camHeader->setObjectName(QStringLiteral("cardHeader"));
    auto *camHeaderLayout = new QHBoxLayout(camHeader);
    camHeaderLayout->setContentsMargins(14, 10, 14, 10);

    m_lblVideoTitle = new QLabel(QStringLiteral("实时摄像头画面 · 考勤模式 (640×480)"), camHeader);
    m_lblVideoTitle->setObjectName(QStringLiteral("sectionTitle"));
    m_lblDetectorHint = new QLabel(QStringLiteral("YuNet 端侧检测初始化中..."), camHeader);
    m_lblDetectorHint->setObjectName(QStringLiteral("mutedLabel"));

    camHeaderLayout->addWidget(m_lblVideoTitle);
    camHeaderLayout->addStretch();
    camHeaderLayout->addWidget(m_lblDetectorHint);
    cameraCardLayout->addWidget(camHeader);

    // 视频预览区
    // 关键细节：设置 QSizePolicy::Ignored 让预览框尺寸完全听从布局分配，
    // 防止 setPixmap() 后 QLabel 的 sizeHint 随图像变大而把主窗口越撑越大且无法缩小。
    m_lblVideoPreview = new QLabel(QStringLiteral("摄像头启动中...\n（请正对摄像头）"), cameraCard);
    m_lblVideoPreview->setObjectName(QStringLiteral("videoPreview"));
    m_lblVideoPreview->setAlignment(Qt::AlignCenter);
    m_lblVideoPreview->setMinimumHeight(380);
    m_lblVideoPreview->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Ignored);
    cameraCardLayout->addWidget(m_lblVideoPreview, 1);

    // 摄像头卡片底栏：识别状态反馈（徽章 + 说明 + SFace 余弦相似度）
    auto *camFooter = new QFrame(cameraCard);
    camFooter->setObjectName(QStringLiteral("cardFooter"));
    auto *camFooterLayout = new QHBoxLayout(camFooter);
    camFooterLayout->setContentsMargins(14, 10, 14, 10);
    camFooterLayout->setSpacing(10);

    m_lblRecBadge = new QLabel(QStringLiteral("就绪"), camFooter);
    m_lblRecBadge->setObjectName(QStringLiteral("statusBadge"));
    m_lblRecBadge->setProperty("level", QStringLiteral("default"));

    m_lblRecMessage = new QLabel(QStringLiteral("请面向摄像头，点击下方按钮发起打卡或门禁核验。"), camFooter);
    m_lblRecMessage->setObjectName(QStringLiteral("recMessageLabel"));

    m_lblRecScore = new QLabel(QStringLiteral("Cosine: -- / 阈值 %1")
                                   .arg(common::kDefaultCosineThreshold, 0, 'f', 2),
                               camFooter);
    m_lblRecScore->setObjectName(QStringLiteral("monoMutedLabel"));

    camFooterLayout->addWidget(m_lblRecBadge);
    camFooterLayout->addWidget(m_lblRecMessage, 1);
    camFooterLayout->addWidget(m_lblRecScore);
    cameraCardLayout->addWidget(camFooter);

    leftCol->addWidget(cameraCard, 1);

    // 底部三个核心操作按钮（考勤模式下“上班打卡”为主色强调，门禁模式下自动切至“门禁刷脸开锁”）
    auto *actionRow = new QHBoxLayout();
    actionRow->setSpacing(12);

    m_btnClockIn = createActionButton(
        QStringLiteral("上班打卡"),
        QStringLiteral("抓拍 → TCP → SFace 1:N"),
        QStringLiteral("actionPrimaryBtn"),
        bodyWidget);
    m_btnClockOut = createActionButton(
        QStringLiteral("下班打卡"),
        QStringLiteral("校验工时与早退状态"),
        QStringLiteral("actionSecondaryBtn"),
        bodyWidget);
    m_btnGateVerify = createActionButton(
        QStringLiteral("门禁刷脸开锁"),
        QStringLiteral("仅在职白名单放行"),
        QStringLiteral("actionSecondaryBtn"),
        bodyWidget);

    actionRow->addWidget(m_btnClockIn, 1);
    actionRow->addWidget(m_btnClockOut, 1);
    actionRow->addWidget(m_btnGateVerify, 1);
    leftCol->addLayout(actionRow);

    // 三个核验按钮共享同一套抓拍->质检->发送管线 handleFaceAction()，仅消息类型与文案不同
    connect(m_btnClockIn, &QPushButton::clicked, this, [this]() {
        emit clockInRequested();
        handleFaceAction(common::MsgType::FaceClockInReq, QStringLiteral("上班打卡"));
    });
    connect(m_btnClockOut, &QPushButton::clicked, this, [this]() {
        emit clockOutRequested();
        handleFaceAction(common::MsgType::FaceClockOutReq, QStringLiteral("下班打卡"));
    });
    connect(m_btnGateVerify, &QPushButton::clicked, this, [this]() {
        emit gateVerifyRequested();
        handleFaceAction(common::MsgType::FaceGateVerifyReq, QStringLiteral("门禁刷脸开锁"));
    });

    // --- 右侧：员工自助业务 + 本机操作回执 ---
    auto *rightCol = new QVBoxLayout();
    rightCol->setSpacing(14);

    auto *serviceCard = new QFrame(bodyWidget);
    serviceCard->setObjectName(QStringLiteral("panelCard"));
    auto *serviceLayout = new QVBoxLayout(serviceCard);
    serviceLayout->setContentsMargins(14, 14, 14, 14);
    serviceLayout->setSpacing(10);

    auto *lblServiceTitle = new QLabel(QStringLiteral("员工自助业务"), serviceCard);
    lblServiceTitle->setObjectName(QStringLiteral("sectionTitle"));
    serviceLayout->addWidget(lblServiceTitle);

    auto *btnRegister = createServiceButton(
        QStringLiteral("录入员工信息 (入职注册)"),
        QStringLiteral("采集清晰人脸照片 + 身份资料，提交管理员审核建档"),
        true,
        serviceCard);
    auto *btnLeave = createServiceButton(
        QStringLiteral("请假申请"),
        QStringLiteral("填写工号 / 日期 / 事由 →"),
        false,
        serviceCard);
    auto *btnResign = createServiceButton(
        QStringLiteral("离职申请"),
        QStringLiteral("审批后自动撤销门禁 →"),
        false,
        serviceCard);
    auto *btnAdvance = createServiceButton(
        QStringLiteral("出差备用金申请"),
        QStringLiteral("目的地 / 天数 / 金额 →"),
        false,
        serviceCard);

    serviceLayout->addWidget(btnRegister);
    serviceLayout->addWidget(btnLeave);
    serviceLayout->addWidget(btnResign);
    serviceLayout->addWidget(btnAdvance);
    rightCol->addWidget(serviceCard);

    // 四个自助入口统一路由至 onOpenSelfService()，按枚举构造对应模态弹窗
    connect(btnRegister, &QPushButton::clicked, this, [this]() { onOpenSelfService(SelfServiceDialog::Type::Register); });
    connect(btnLeave, &QPushButton::clicked, this, [this]() { onOpenSelfService(SelfServiceDialog::Type::Leave); });
    connect(btnResign, &QPushButton::clicked, this, [this]() { onOpenSelfService(SelfServiceDialog::Type::Resign); });
    connect(btnAdvance, &QPushButton::clicked, this, [this]() { onOpenSelfService(SelfServiceDialog::Type::Advance); });

    // 本机操作回执卡片：使用只读样式的 QListWidget 实时滚屏记录操作结果
    auto *logCard = new QFrame(bodyWidget);
    logCard->setObjectName(QStringLiteral("panelCard"));
    auto *logLayout = new QVBoxLayout(logCard);
    logLayout->setContentsMargins(14, 14, 14, 14);
    logLayout->setSpacing(8);

    auto *lblLogTitle = new QLabel(QStringLiteral("本机操作回执"), logCard);
    lblLogTitle->setObjectName(QStringLiteral("sectionTitle"));
    logLayout->addWidget(lblLogTitle);

    m_listLogs = new QListWidget(logCard);
    m_listLogs->setObjectName(QStringLiteral("receiptList"));
    m_listLogs->setFocusPolicy(Qt::NoFocus); // 禁止虚线焦点框，提升纯展示列表观感
    logLayout->addWidget(m_listLogs, 1);

    rightCol->addWidget(logCard, 1);

    // 主体两栏按 7:5 权重水平伸缩
    bodyLayout->addLayout(leftCol, 7);
    bodyLayout->addLayout(rightCol, 5);
    rootLayout->addWidget(bodyWidget, 1);
}

/**
 * @brief 初始化端侧摄像头采集与 YuNet 人脸检测子系统
 *
 * 先连接信号再调用 initDetector() 和 start()，确保初始化过程中抛出的任何错误或状态都能被界面捕获。
 */
void ClientWindow::initCamera()
{
    m_cameraWorker = new CameraWorker(this);

    connect(m_cameraWorker, &CameraWorker::frameReady,
            this, &ClientWindow::setVideoFrame);
    connect(m_cameraWorker, &CameraWorker::faceStatusChanged,
            this, &ClientWindow::onFaceStatusChanged);
    connect(m_cameraWorker, &CameraWorker::errorOccurred,
            this, &ClientWindow::onCameraError);

    if (m_cameraWorker->initDetector()) {
        m_lblDetectorHint->setText(QStringLiteral("YuNet 端侧检测就绪"));
    }
    m_cameraWorker->start();
}

/**
 * @brief 初始化 TCP 客户端网络子系统并自动连接服务端
 *
 * 支持通过环境变量 FACEGATE_SERVER_HOST / FACEGATE_SERVER_PORT 覆盖默认服务端地址，
 * 便于跨主机部署或自动化联调测试而无需重新编译代码。
 */
void ClientWindow::initNetwork()
{
    m_tcpClient = new TcpClient(this);

    connect(m_tcpClient, &TcpClient::connectionStateChanged,
            this, &ClientWindow::onTcpConnectionStateChanged);
    connect(m_tcpClient, &TcpClient::broadcastReceived,
            this, &ClientWindow::onBroadcastReceived);
    connect(m_tcpClient, &TcpClient::faceVerifyRespReceived,
            this, &ClientWindow::onFaceVerifyRespReceived);
    connect(m_tcpClient, &TcpClient::applySubmitRespReceived,
            this, &ClientWindow::onApplySubmitRespReceived);
    connect(m_tcpClient, &TcpClient::errorOccurred,
            this, &ClientWindow::onTcpError);

    // 读取环境变量覆盖服务端 IP（未设置时回落到 common::kDefaultServerHost）
    const QString host = qEnvironmentVariable(
        "FACEGATE_SERVER_HOST",
        QString::fromLatin1(common::kDefaultServerHost));

    // 读取环境变量覆盖服务端端口并校验合法端口号区间 (1..65535)
    quint16 port = common::kDefaultServerPort;
    const QString portEnv = qEnvironmentVariable("FACEGATE_SERVER_PORT");
    if (!portEnv.isEmpty()) {
        bool ok = false;
        const uint parsed = portEnv.toUInt(&ok);
        if (ok && parsed > 0 && parsed <= 65535) {
            port = static_cast<quint16>(parsed);
        }
    }

    appendReceiptLog(QStringLiteral("正在连接服务端 %1:%2（终端 %3）...")
                         .arg(host)
                         .arg(port)
                         .arg(m_tcpClient->clientId()));
    m_tcpClient->connectToServer(host, port);
}

/**
 * @brief 动态切换主操作按钮及其内部双行 QLabel 的主/次样式
 *
 * 因为按钮与内部文字颜色通过不同的 objectName 在 QSS 中分别定义，
 * 切换 objectName 后必须对按钮和每个子 QLabel 执行 unpolish/polish 以立即生效。
 */
void ClientWindow::setActionButtonPrimary(QPushButton *btn, bool primary)
{
    if (!btn) {
        return;
    }

    btn->setObjectName(primary ? QStringLiteral("actionPrimaryBtn")
                               : QStringLiteral("actionSecondaryBtn"));
    btn->style()->unpolish(btn);
    btn->style()->polish(btn);

    // 按创建时打上的 role 动态属性区分主标题与副标题，避免依赖子控件顺序
    const auto labels = btn->findChildren<QLabel *>();
    for (QLabel *lbl : labels) {
        const QString role = lbl->property("role").toString();
        if (role == QStringLiteral("title")) {
            lbl->setObjectName(primary ? QStringLiteral("actionPrimaryTitle")
                                       : QStringLiteral("actionTitle"));
        } else if (role == QStringLiteral("sub")) {
            lbl->setObjectName(primary ? QStringLiteral("actionPrimarySub")
                                       : QStringLiteral("actionSub"));
        }
        lbl->style()->unpolish(lbl);
        lbl->style()->polish(lbl);
    }
}

/**
 * @brief 切换终端工作模式（考勤模式 / 门禁模式）
 *
 * 切换模式仅调整视觉主次焦点与视频栏标题，不禁用任何按钮，
 * 方便员工在任意模式下都能直接完成打卡或门禁核验。
 */
void ClientWindow::onModeChanged(ClientTitleBar::Mode mode)
{
    m_currentMode = mode;
    emit modeChanged(mode);

    const bool isGateMode = (mode == ClientTitleBar::Mode::AccessGate);
    setActionButtonPrimary(m_btnClockIn, !isGateMode);
    setActionButtonPrimary(m_btnGateVerify, isGateMode);

    m_lblVideoTitle->setText(
        isGateMode
            ? QStringLiteral("实时摄像头画面 · 门禁模式 (640×480)")
            : QStringLiteral("实时摄像头画面 · 考勤模式 (640×480)"));

    appendReceiptLog(isGateMode
                         ? QStringLiteral("已切换至门禁模式（所有核验按钮均可直接使用）")
                         : QStringLiteral("已切换至考勤模式（所有核验按钮均可直接使用）"));
}

/**
 * @brief 执行「端侧人脸质检抓拍 -> 网络连通性检查 -> 发送 TCP 核验请求」三段式管线
 *
 * 每一步都会在底栏给出即时反馈并启动 m_resultHoldTimer，防止被下一帧人脸检测状态立刻冲掉。
 */
void ClientWindow::handleFaceAction(common::MsgType type, const QString &actionLabel)
{
    // 第一关：端侧 YuNet 质检抓拍（拦截无人、多人、过小或模糊画面，节省服务端算力）
    QByteArray jpegBytes;
    QString errMsg;
    if (!m_cameraWorker || !m_cameraWorker->captureValidFaceJpeg(jpegBytes, nullptr, &errMsg)) {
        const QString reason = errMsg.isEmpty() ? QStringLiteral("前端人脸质检未通过") : errMsg;
        setRecognitionFeedback(QStringLiteral("前端拦截"), reason, QString(), QStringLiteral("warning"));
        appendReceiptLog(QStringLiteral("「%1」被前端拦截：%2").arg(actionLabel, reason));
        m_resultHoldTimer->start();
        return;
    }

    // 第二关：检查 TCP 连接态，离线时明确提示用户等待自动重连
    if (!m_tcpClient || !m_tcpClient->isConnected()) {
        const QString msg = QStringLiteral("服务端未连接，已暂停发送（正在自动重连）");
        setRecognitionFeedback(QStringLiteral("网络离线"), msg, QString(), QStringLiteral("error"));
        appendReceiptLog(QStringLiteral("「%1」失败：%2").arg(actionLabel, msg));
        m_resultHoldTimer->start();
        return;
    }

    // 第三关：打包人脸 JPEG 发送至服务端执行 SFace 1:N 识别与考勤/门禁业务裁决
    if (m_tcpClient->sendFaceVerify(type, jpegBytes)) {
        const double kb = static_cast<double>(jpegBytes.size()) / 1024.0;
        setRecognitionFeedback(
            QStringLiteral("核验中"),
            QStringLiteral("已抓拍正脸（%1 KB），等待服务端 SFace 1:N 裁决...").arg(kb, 0, 'f', 1),
            QString(),
            QStringLiteral("default"));
        appendReceiptLog(QStringLiteral("已发送「%1」抓拍请求（%2 KB）").arg(actionLabel).arg(kb, 0, 'f', 1));
        m_resultHoldTimer->start();
    }
}

/**
 * @brief 实时展示 CameraWorker 推送的端侧 YuNet 人脸检测状态
 *
 * 右上角检测简报始终实时刷新；底部反馈栏仅在 m_resultHoldTimer 未激活时才刷新，
 * 从而保证刚返回的打卡成功/门禁拒绝等重要结果能稳定停留 4.5 秒供用户阅读。
 */
void ClientWindow::onFaceStatusChanged(CameraWorker::FaceQualityStatus status,
                                       int faceCount,
                                       float score,
                                       const QString &hint)
{
    QString headerText;
    QString badge = QStringLiteral("就绪");
    QString level = QStringLiteral("default");

    switch (status) {
    case CameraWorker::FaceQualityStatus::Valid:
        headerText = QStringLiteral("YuNet · 单人正脸 (%1%)").arg(qRound(score * 100.0f));
        badge = QStringLiteral("已对准");
        level = QStringLiteral("success");
        break;
    case CameraWorker::FaceQualityStatus::TooSmall:
        headerText = QStringLiteral("YuNet · 请靠近 / 对焦");
        badge = QStringLiteral("画质提示");
        level = QStringLiteral("warning");
        break;
    case CameraWorker::FaceQualityStatus::MultipleFaces:
        headerText = QStringLiteral("YuNet · 检测到 %1 人").arg(faceCount);
        badge = QStringLiteral("多人警告");
        level = QStringLiteral("error");
        break;
    case CameraWorker::FaceQualityStatus::NoFace:
        headerText = QStringLiteral("YuNet · 未检测到人脸");
        badge = QStringLiteral("待识别");
        level = QStringLiteral("default");
        break;
    case CameraWorker::FaceQualityStatus::ModelMissing:
        headerText = QStringLiteral("YuNet 模型缺失");
        badge = QStringLiteral("模型缺失");
        level = QStringLiteral("error");
        break;
    case CameraWorker::FaceQualityStatus::NoCamera:
        headerText = QStringLiteral("无摄像头（支持选图注册）");
        badge = QStringLiteral("无摄像头");
        level = QStringLiteral("warning");
        break;
    }

    if (m_lblDetectorHint) {
        m_lblDetectorHint->setText(headerText);
    }

    // 仅当没有重要核验结果正在“保持展示期”时，才用实时检测提示更新底部反馈条
    if (!m_resultHoldTimer->isActive()) {
        setRecognitionFeedback(badge, hint, QString(), level);
    }
}

/**
 * @brief 处理摄像头设备打开失败或异常中断通知
 */
void ClientWindow::onCameraError(const QString &message)
{
    setRecognitionFeedback(QStringLiteral("设备异常"), message, QString(), QStringLiteral("error"));
    appendReceiptLog(message);
    m_resultHoldTimer->start();
}

/**
 * @brief 处理 TCP 连接状态变化：更新标题栏并仅在状态真正跳变时记录日志（防止重连周期刷屏）
 */
void ClientWindow::onTcpConnectionStateChanged(bool connected, const QString &endpoint)
{
    setTcpStatus(connected, endpoint);

    if (!m_hasLoggedTcpState || m_lastTcpConnected != connected) {
        m_hasLoggedTcpState = true;
        m_lastTcpConnected = connected;
        if (connected) {
            // 连接恢复后清空上次错误缓存，确保下次再出错时能重新记录
            m_lastTcpError.clear();
            appendReceiptLog(QStringLiteral("TCP 已连接至服务端 %1").arg(endpoint));
        } else {
            appendReceiptLog(QStringLiteral("TCP 与服务端 %1 断开，%2 秒后自动重连")
                                 .arg(endpoint)
                                 .arg(common::kReconnectIntervalMs / 1000));
        }
    }
}

/**
 * @brief 处理服务端广播推送：拼接发送时间更新顶部广播条，并同步记入本机回执列表
 */
void ClientWindow::onBroadcastReceived(const QString &content, const QString &createdAt)
{
    const QString display = createdAt.isEmpty()
                                ? content
                                : QStringLiteral("[%1] %2").arg(createdAt, content);
    setBroadcastMessage(display);
    appendReceiptLog(QStringLiteral("系统广播：%1").arg(content));
}

/**
 * @brief 解析服务端返回的刷脸核验裁决 JSON，并映射到界面徽章颜色、文案与相似度指标
 *
 * 状态映射涵盖：DENIED（拒绝/识别失败）、COOLDOWN（60 秒冷却防刷）、LATE（迟到）、
 * EARLY_LEAVE（早退）、GRANTED（门禁放行）以及正常上下班打卡成功。
 */
void ClientWindow::onFaceVerifyRespReceived(const QJsonObject &resp)
{
    const bool ok = resp.value(QStringLiteral("ok")).toBool(false);
    const QString action = resp.value(QStringLiteral("action")).toString();
    const QString empId = resp.value(QStringLiteral("emp_id")).toString();
    const QString name = resp.value(QStringLiteral("name")).toString();
    const double similarity = resp.value(QStringLiteral("similarity")).toDouble(0.0);
    const double threshold = resp.value(QStringLiteral("threshold")).toDouble(common::kDefaultCosineThreshold);
    const QString status = resp.value(QStringLiteral("status")).toString();
    const QString message = resp.value(QStringLiteral("message")).toString();
    const QString serverTime = resp.value(QStringLiteral("server_time")).toString();

    // 1. 依据业务状态码判定状态徽章文本与 QSS 语义色阶（success / warning / error）
    QString badge;
    QString level;
    if (!ok || status == QStringLiteral("DENIED")) {
        level = QStringLiteral("error");
        badge = (action == QStringLiteral("gate_verify"))
                    ? QStringLiteral("门禁拒绝")
                    : QStringLiteral("识别失败");
    } else if (status == QStringLiteral("COOLDOWN")) {
        level = QStringLiteral("warning");
        badge = QStringLiteral("冷却防刷");
    } else if (status == QStringLiteral("LATE")) {
        level = QStringLiteral("warning");
        badge = QStringLiteral("迟到打卡");
    } else if (status == QStringLiteral("EARLY_LEAVE")) {
        level = QStringLiteral("warning");
        badge = QStringLiteral("早退打卡");
    } else if (status == QStringLiteral("GRANTED") || action == QStringLiteral("gate_verify")) {
        level = QStringLiteral("success");
        badge = QStringLiteral("门禁放行");
    } else if (action == QStringLiteral("clock_out")) {
        level = QStringLiteral("success");
        badge = QStringLiteral("下班成功");
    } else {
        level = QStringLiteral("success");
        badge = QStringLiteral("打卡成功");
    }

    // 2. 组装识别到的员工身份标识（“姓名 (工号)”）
    QString who;
    if (!name.isEmpty() && !empId.isEmpty()) {
        who = QStringLiteral("%1 (%2)").arg(name, empId);
    } else if (!name.isEmpty()) {
        who = name;
    } else if (!empId.isEmpty()) {
        who = empId;
    }

    // 3. 拼装面向用户的完整提示语，避免员工名或服务端时间重复拼接
    QString displayMsg;
    if (!who.isEmpty() && !message.isEmpty()) {
        displayMsg = message.contains(who) ? message : QStringLiteral("%1 · %2").arg(who, message);
    } else if (!message.isEmpty()) {
        displayMsg = message;
    } else {
        displayMsg = who.isEmpty() ? badge : QStringLiteral("%1 · %2").arg(who, badge);
    }

    if (!serverTime.isEmpty() && !displayMsg.contains(serverTime)) {
        displayMsg += QStringLiteral(" [%1]").arg(serverTime);
    }

    const QString scoreText = QStringLiteral("Cosine: %1 / 阈值 %2")
                                  .arg(similarity, 0, 'f', 2)
                                  .arg(threshold, 0, 'f', 2);

    // 4. 刷新底栏与回执日志，并开启 4.5s 结果保持窗口
    setRecognitionFeedback(badge, displayMsg, scoreText, level);
    appendReceiptLog(QStringLiteral("[%1] %2（Cosine %3）")
                         .arg(badge, displayMsg)
                         .arg(similarity, 0, 'f', 2));
    m_resultHoldTimer->start();
}

/**
 * @brief 解析服务端返回的自助业务提交回执 JSON，展示受理单号与结果
 */
void ClientWindow::onApplySubmitRespReceived(const QJsonObject &resp)
{
    const bool ok = resp.value(QStringLiteral("ok")).toBool(false);
    const QString reqType = resp.value(QStringLiteral("req_type")).toString();
    const qint64 requestId = resp.value(QStringLiteral("request_id")).toVariant().toLongLong();
    const QString message = resp.value(QStringLiteral("message")).toString();

    const QString typeLabel = reqTypeDisplayName(reqType);
    const QString badge = ok ? QStringLiteral("已受理") : QStringLiteral("提交失败");
    const QString level = ok ? QStringLiteral("success") : QStringLiteral("error");

    QString receiptText;
    if (ok && requestId > 0) {
        receiptText = QStringLiteral("%1回执 #%2：%3")
                          .arg(typeLabel)
                          .arg(requestId)
                          .arg(message.isEmpty() ? QStringLiteral("已提交管理员审核") : message);
    } else {
        receiptText = QStringLiteral("%1：%2")
                          .arg(typeLabel, message.isEmpty() ? badge : message);
    }

    setRecognitionFeedback(badge, receiptText, QString(), level);
    appendReceiptLog(receiptText);
    m_resultHoldTimer->start();
}

/**
 * @brief 处理 TCP 网络层报错：与上次错误相同时直接忽略，避免自动重连期间刷屏回执列表
 */
void ClientWindow::onTcpError(const QString &message)
{
    if (message == m_lastTcpError) {
        return;
    }
    m_lastTcpError = message;
    appendReceiptLog(message);
}

/**
 * @brief 从 Qt 内嵌资源（qrc）加载亮色或暗色 QSS 样式表并应用到整个主窗口
 */
void ClientWindow::applyTheme(bool dark)
{
    m_darkTheme = dark;
    m_titleBar->setDarkThemeChecked(dark);

    const QString path = dark
                             ? QStringLiteral(":/client/styles/theme_dark.qss")
                             : QStringLiteral(":/client/styles/theme_light.qss");
    QFile file(path);
    if (file.open(QIODevice::ReadOnly | QIODevice::Text)) {
        setStyleSheet(QString::fromUtf8(file.readAll()));
    }
}

/**
 * @brief 响应标题栏按钮点击，反转当前主题状态并重新加载样式表
 */
void ClientWindow::onToggleTheme()
{
    applyTheme(!m_darkTheme);
}

/**
 * @brief 弹出员工自助业务模态对话框，完成入职拍照/选图桥接以及协议提交
 *
 * 【交互流程】
 * 1. 创建栈上 SelfServiceDialog 并同步主窗口当前 QSS 主题；
 * 2. 若为入职注册类型，将弹窗的「摄像头抓拍」「选图」信号桥接到 CameraWorker 质检方法；
 * 3. 调用 exec() 阻塞等待用户操作，取消则直接返回；
 * 4. 确认提交后检查 TCP 连接，按业务类型调用 TcpClient 对应接口发送给服务端。
 */
void ClientWindow::onOpenSelfService(SelfServiceDialog::Type type)
{
    SelfServiceDialog dialog(type, this);
    // 显式透传主窗口当前主题样式表，确保独立顶层模态框与主窗口亮/暗色一致
    dialog.setStyleSheet(styleSheet());

    if (type == SelfServiceDialog::Type::Register) {
        // 桥接「摄像头抓拍」：直接从 CameraWorker 当前帧抓拍并执行 YuNet 单人清晰度质检
        connect(&dialog, &SelfServiceDialog::capturePhotoRequested, this, [this, &dialog]() {
            QByteArray jpeg;
            QImage preview;
            QString err;
            if (m_cameraWorker && m_cameraWorker->captureValidFaceJpeg(jpeg, &preview, &err)) {
                dialog.setCapturedPhoto(
                    preview,
                    jpeg,
                    QStringLiteral("摄像头抓拍通过（单人正脸 · %1 KB）")
                        .arg(static_cast<double>(jpeg.size()) / 1024.0, 0, 'f', 1),
                    true);
            } else {
                const QString msg = err.isEmpty() ? QStringLiteral("摄像头抓拍失败") : err;
                dialog.setCapturedPhoto(QImage(), QByteArray(), msg, false);
                QMessageBox::warning(&dialog, QStringLiteral("前端人脸质检未通过"), msg);
            }
        });

        // 桥接「选图」：允许无摄像头环境或已有证件照的员工从本地导入照片，同样经过 YuNet 质检
        connect(&dialog, &SelfServiceDialog::selectPhotoRequested, this, [this, &dialog]() {
            const QString filePath = QFileDialog::getOpenFileName(
                &dialog,
                QStringLiteral("选择员工单人正面照片"),
                QString(),
                QStringLiteral("图片文件 (*.jpg *.jpeg *.png *.bmp *.webp);;所有文件 (*)"));
            if (filePath.isEmpty()) {
                return;
            }

            QByteArray jpeg;
            QImage preview;
            QString err;
            if (m_cameraWorker && m_cameraWorker->validateImageFileForRegister(filePath, jpeg, &preview, &err)) {
                dialog.setCapturedPhoto(
                    preview,
                    jpeg,
                    QStringLiteral("本地照片质检通过（单人正脸 · %1 KB）")
                        .arg(static_cast<double>(jpeg.size()) / 1024.0, 0, 'f', 1),
                    true);
            } else {
                const QString msg = err.isEmpty() ? QStringLiteral("所选照片未通过人脸质检") : err;
                dialog.setCapturedPhoto(preview, QByteArray(), msg, false);
                QMessageBox::warning(&dialog, QStringLiteral("本地照片质检未通过"), msg);
            }
        });
    }

    // 模态运行弹窗；若用户点击取消或关闭窗口则不继续提交
    if (dialog.exec() != QDialog::Accepted) {
        return;
    }

    const auto data = dialog.formData();
    emit selfServiceSubmitted(type, data);

    // 提交前确认 TCP 在线，离线时提醒用户等待自动重连
    if (!m_tcpClient || !m_tcpClient->isConnected()) {
        const QString msg = QStringLiteral("服务端未连接，无法提交「%1」，请等待重连后再试。")
                                .arg(dialog.windowTitle());
        QMessageBox::warning(this, QStringLiteral("网络未连接"), msg);
        appendReceiptLog(msg);
        return;
    }

    // 按业务类型分发至 TcpClient 对应的协议封装发送函数
    bool sent = false;
    switch (type) {
    case SelfServiceDialog::Type::Register:
        sent = m_tcpClient->sendApplyRegister(
            data.value(QStringLiteral("name")),
            data.value(QStringLiteral("id_card")),
            data.value(QStringLiteral("phone")),
            data.value(QStringLiteral("address")),
            dialog.capturedPhotoJpeg());
        break;
    case SelfServiceDialog::Type::Leave:
        sent = m_tcpClient->sendApplyLeave(
            data.value(QStringLiteral("emp_id")),
            data.value(QStringLiteral("name")),
            data.value(QStringLiteral("leave_type")),
            data.value(QStringLiteral("start_date")),
            data.value(QStringLiteral("end_date")),
            data.value(QStringLiteral("reason")));
        break;
    case SelfServiceDialog::Type::Resign:
        sent = m_tcpClient->sendApplyResign(
            data.value(QStringLiteral("emp_id")),
            data.value(QStringLiteral("name")),
            data.value(QStringLiteral("leave_date")),
            data.value(QStringLiteral("reason")));
        break;
    case SelfServiceDialog::Type::Advance:
        sent = m_tcpClient->sendApplyAdvance(
            data.value(QStringLiteral("emp_id")),
            data.value(QStringLiteral("name")),
            data.value(QStringLiteral("destination")),
            dialog.advanceDays(),
            dialog.advanceAmount(),
            data.value(QStringLiteral("reason")));
        break;
    }

    if (sent) {
        appendReceiptLog(QStringLiteral("已向服务端提交「%1」，等待受理回执...").arg(dialog.windowTitle()));
    } else {
        appendReceiptLog(QStringLiteral("发送「%1」失败，请检查网络连接").arg(dialog.windowTitle()));
    }
}

/**
 * @brief 将摄像头采集帧渲染到视频预览标签
 *
 * 【HiDPI 等比铺满居中裁剪步骤】
 * 1. 取预览框逻辑内容尺寸 targetSize；
 * 2. 乘以 devicePixelRatioF() 换算为高分屏物理像素尺寸 pixelSize；
 * 3. 使用 KeepAspectRatioByExpanding + SmoothTransformation 等比缩放至完全覆盖 pixelSize；
 * 4. 从正中心裁剪出与 pixelSize 精确一致的区域，避免人物拉伸变形和四周黑边；
 * 5. 将 DPR 写回 QPixmap，确保 Qt 以 1:1 物理像素清晰绘制。
 */
void ClientWindow::setVideoFrame(const QImage &frame)
{
    if (frame.isNull()) {
        return;
    }

    const QSize targetSize = m_lblVideoPreview->contentsRect().size();
    if (targetSize.isEmpty()) {
        return;
    }

    // 等比放大至铺满预览区并居中裁剪（类似 CSS object-fit: cover），无黑边且人物不变形
    const qreal dpr = m_lblVideoPreview->devicePixelRatioF();
    const QSize pixelSize = targetSize * dpr;
    const QImage scaled = frame.scaled(
        pixelSize,
        Qt::KeepAspectRatioByExpanding,
        Qt::SmoothTransformation);

    const int cropX = (scaled.width() - pixelSize.width()) / 2;
    const int cropY = (scaled.height() - pixelSize.height()) / 2;
    QPixmap pixmap = QPixmap::fromImage(
        scaled.copy(cropX, cropY, pixelSize.width(), pixelSize.height()));
    pixmap.setDevicePixelRatio(dpr);
    m_lblVideoPreview->setPixmap(pixmap);
}

/**
 * @brief 转发 TCP 连接状态到顶部标题栏
 */
void ClientWindow::setTcpStatus(bool connected, const QString &endpoint)
{
    m_titleBar->setTcpStatus(connected, endpoint);
}

/**
 * @brief 更新顶部系统广播栏文字
 */
void ClientWindow::setBroadcastMessage(const QString &message)
{
    m_lblBroadcast->setText(message);
}

/**
 * @brief 更新摄像头卡片底部的识别结果状态徽章、说明文本及相似度数值
 *
 * 通过动态属性 "level" + unpolish/polish 动态切换徽章的背景色与文字色。
 */
void ClientWindow::setRecognitionFeedback(const QString &badgeText,
                                          const QString &message,
                                          const QString &scoreText,
                                          const QString &level)
{
    m_lblRecBadge->setText(badgeText);
    m_lblRecBadge->setProperty("level", level);
    m_lblRecBadge->style()->unpolish(m_lblRecBadge);
    m_lblRecBadge->style()->polish(m_lblRecBadge);

    m_lblRecMessage->setText(message);
    if (!scoreText.isEmpty()) {
        m_lblRecScore->setText(scoreText);
    }
}

/**
 * @brief 在右侧回执列表首行插入带 HH:mm:ss 时间戳的记录，并维持最多 50 条的滑动上限
 *
 * 注意：QListWidget::takeItem() 会把项的所有权移交给调用者，因此必须显式 delete 防止内存泄漏。
 */
void ClientWindow::appendReceiptLog(const QString &message)
{
    const QString line = QStringLiteral("%1 · %2")
                             .arg(QTime::currentTime().toString(QStringLiteral("HH:mm:ss")), message);
    m_listLogs->insertItem(0, line);
    while (m_listLogs->count() > 50) {
        delete m_listLogs->takeItem(m_listLogs->count() - 1);
    }
}

/**
 * @brief 监听窗口状态变化（最大化 / 还原），刷新根容器的 maximized 动态属性
 *
 * 最大化时由 QSS 移除外框圆角使界面严丝合缝贴合屏幕边缘，还原时自动恢复圆角。
 */
void ClientWindow::changeEvent(QEvent *event)
{
    if (event->type() == QEvent::WindowStateChange && m_rootFrame) {
        m_rootFrame->setProperty("maximized", isMaximized());
        m_rootFrame->style()->unpolish(m_rootFrame);
        m_rootFrame->style()->polish(m_rootFrame);
    }
    QMainWindow::changeEvent(event);
}

/**
 * @brief 边缘命中测试：检测局部坐标 pos 是否落在窗口四周 kResizeMargin 像素宽的缩放热区内
 *
 * 支持同时命中相邻两条边（例如 LeftEdge | TopEdge）以实现四个顶角的对角线缩放；
 * 窗口最大化时禁止边缘缩放，直接返回空边缘集合。
 */
Qt::Edges ClientWindow::hitTestEdges(const QPoint &pos) const
{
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

/**
 * @brief 鼠标按下事件：若光标位于无边框窗口缩放热区，则委托 Qt6 原生系统缩放接口处理
 *
 * QWindow::startSystemResize() 直接向 Wayland 合成器或 X11 窗口管理器请求交互式缩放，
 * 避免手动 setGeometry 带来的闪烁与 Wayland 兼容性问题。
 */
void ClientWindow::mousePressEvent(QMouseEvent *event)
{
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

/**
 * @brief 鼠标移动事件：根据当前光标所处窗口边缘实时更新双向缩放光标形状
 */
void ClientWindow::mouseMoveEvent(QMouseEvent *event)
{
    const Qt::Edges edges = hitTestEdges(event->position().toPoint());
    if ((edges == (Qt::LeftEdge | Qt::TopEdge)) || (edges == (Qt::RightEdge | Qt::BottomEdge))) {
        setCursor(Qt::SizeFDiagCursor); // 左上-右下对角缩放光标
    } else if ((edges == (Qt::RightEdge | Qt::TopEdge)) || (edges == (Qt::LeftEdge | Qt::BottomEdge))) {
        setCursor(Qt::SizeBDiagCursor); // 右上-左下对角缩放光标
    } else if (edges & (Qt::LeftEdge | Qt::RightEdge)) {
        setCursor(Qt::SizeHorCursor);   // 左右水平缩放光标
    } else if (edges & (Qt::TopEdge | Qt::BottomEdge)) {
        setCursor(Qt::SizeVerCursor);   // 上下垂直缩放光标
    } else {
        unsetCursor();                  // 离开热区恢复默认箭头光标
    }
    QMainWindow::mouseMoveEvent(event);
}
