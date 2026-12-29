/**
 * @file title_bar.cpp
 * @brief 客户端自定义顶部标题栏（ClientTitleBar）的实现文件
 *
 * 【核心 Qt6 / Linux 机制说明】
 * 1. QButtonGroup 互斥管理：将两个 checkable 按钮绑定到同一 QButtonGroup 并开启 exclusive，
 *    借助枚举值作为按钮 ID，一行 lambda 即可把点击事件映射为强类型 Mode 信号。
 * 2. 动态属性 + unpolish/polish：Qt 样式表（QSS）不会在 setProperty() 后自动重算匹配规则，
 *    必须调用 style()->unpolish(w) 与 style()->polish(w) 强制刷新控件样式。
 * 3. Wayland / X11 原生窗口拖拽：在 Wayland 协议下，客户端无法获知自身全局坐标，传统的
 *    mouseMoveEvent + move() 拖拽会失效；Qt6 的 QWindow::startSystemMove() 直接把拖拽权
 *    交给窗口管理器/合成器处理，天然兼容 Wayland、X11 与 Windows。
 */

#include "ui/title_bar.h"

#include <QButtonGroup>
#include <QFrame>
#include <QHBoxLayout>
#include <QLabel>
#include <QMouseEvent>
#include <QPushButton>
#include <QStyle>
#include <QTime>
#include <QTimer>
#include <QWindow>

/**
 * @brief 构造标题栏并完成全部子控件布局、信号槽绑定及初始状态设置
 *
 * 布局从左到右依次为：
 * [红/黄/绿三颗窗口控制圆点] [应用标题] <---伸缩空白---> [TCP 状态灯+文本] [考勤/门禁分段开关] [主题按钮] [实时时钟]
 */
ClientTitleBar::ClientTitleBar(QWidget *parent)
    : QWidget(parent)
{
    // 设置 objectName 供 QSS 通过 #titleBar 选择器匹配背景色、底边框和顶部圆角
    setObjectName(QStringLiteral("titleBar"));
    setFixedHeight(50);

    auto *mainLayout = new QHBoxLayout(this);
    mainLayout->setContentsMargins(16, 8, 16, 8);
    mainLayout->setSpacing(10);

    // 1. 左侧三颗窗口控制圆点（红：关闭，黄：最小化，绿：最大化/还原）
    //    固定 13×13 像素且不设置文字，完全由 QSS 的 border-radius 与 background-color 绘制圆点外观
    auto *dotsLayout = new QHBoxLayout();
    dotsLayout->setSpacing(7);

    m_btnClose = new QPushButton(this);
    m_btnClose->setObjectName(QStringLiteral("winBtnClose"));
    m_btnClose->setFixedSize(13, 13);
    m_btnClose->setToolTip(QStringLiteral("关闭"));
    m_btnClose->setCursor(Qt::PointingHandCursor);
    // m_btnClose->setText("x");

    m_btnMinimize = new QPushButton(this);
    m_btnMinimize->setObjectName(QStringLiteral("winBtnMin"));
    m_btnMinimize->setFixedSize(13, 13);
    m_btnMinimize->setToolTip(QStringLiteral("最小化"));
    m_btnMinimize->setCursor(Qt::PointingHandCursor);
    // m_btnMinimize->setText("-");

    m_btnMaximize = new QPushButton(this);
    m_btnMaximize->setObjectName(QStringLiteral("winBtnMax"));
    m_btnMaximize->setFixedSize(13, 13);
    m_btnMaximize->setToolTip(QStringLiteral("最大化 / 还原"));
    m_btnMaximize->setCursor(Qt::PointingHandCursor);
    // m_btnMaximize->setText("+");

    dotsLayout->addWidget(m_btnClose);
    dotsLayout->addWidget(m_btnMinimize);
    dotsLayout->addWidget(m_btnMaximize);
    mainLayout->addLayout(dotsLayout);

    // 2. 应用主标题
    m_lblTitle = new QLabel(QStringLiteral("FaceGate Client — 员工考勤与门禁终端"), this);
    m_lblTitle->setObjectName(QStringLiteral("titleText"));
    mainLayout->addWidget(m_lblTitle);

    // 弹性占位：将左右两侧控件推向标题栏两端，并留出空白区域便于用户按住拖动窗口
    mainLayout->addStretch();

    // 3. TCP 状态指示灯 + 文本（圆点 9×9，颜色由 QSS 属性选择器 [connected="true/false"] 决定）
    auto *statusLayout = new QHBoxLayout();
    statusLayout->setSpacing(6);

    m_lblStatusDot = new QLabel(this);
    m_lblStatusDot->setObjectName(QStringLiteral("tcpStatusDot"));
    m_lblStatusDot->setFixedSize(9, 9);

    m_lblStatusText = new QLabel(this);
    m_lblStatusText->setObjectName(QStringLiteral("tcpStatusText"));

    statusLayout->addWidget(m_lblStatusDot);
    statusLayout->addWidget(m_lblStatusText);
    mainLayout->addLayout(statusLayout);

    // 4. 考勤模式 / 门禁模式 分段切换容器（Segmented Control）
    //    外层 QFrame 绘制胶囊底槽，内部两个 checkable QPushButton 交由 QButtonGroup 保证互斥
    auto *modeFrame = new QFrame(this);
    modeFrame->setObjectName(QStringLiteral("modeSwitchFrame"));
    auto *modeLayout = new QHBoxLayout(modeFrame);
    modeLayout->setContentsMargins(3, 3, 3, 3);
    modeLayout->setSpacing(3);

    m_btnAttendanceMode = new QPushButton(QStringLiteral("考勤模式"), modeFrame);
    m_btnAttendanceMode->setCheckable(true);
    m_btnAttendanceMode->setChecked(true); // 启动默认处于考勤模式
    m_btnAttendanceMode->setCursor(Qt::PointingHandCursor);

    m_btnAccessMode = new QPushButton(QStringLiteral("门禁模式"), modeFrame);
    m_btnAccessMode->setCheckable(true);
    m_btnAccessMode->setCursor(Qt::PointingHandCursor);

    modeLayout->addWidget(m_btnAttendanceMode);
    modeLayout->addWidget(m_btnAccessMode);

    // QButtonGroup(this) 挂在 Qt 对象树下自动释放；setExclusive(true) 保证同一时刻仅有一个按钮保持选中态
    m_modeGroup = new QButtonGroup(this);
    m_modeGroup->setExclusive(true);
    m_modeGroup->addButton(m_btnAttendanceMode, static_cast<int>(Mode::Attendance));
    m_modeGroup->addButton(m_btnAccessMode, static_cast<int>(Mode::AccessGate));

    mainLayout->addWidget(modeFrame);

    // 5. 主题切换按钮（默认亮色主题下文案显示目标状态“暗色”）
    m_btnTheme = new QPushButton(QStringLiteral("暗色"), this);
    m_btnTheme->setObjectName(QStringLiteral("themeSwitchBtn"));
    m_btnTheme->setCursor(Qt::PointingHandCursor);
    mainLayout->addWidget(m_btnTheme);

    // 6. 等宽实时时钟（固定最小宽度 68px 并右对齐，避免数字跳变导致左侧控件抖动）
    m_lblClock = new QLabel(this);
    m_lblClock->setObjectName(QStringLiteral("clockLabel"));
    m_lblClock->setMinimumWidth(68);
    m_lblClock->setAlignment(Qt::AlignRight | Qt::AlignVCenter);
    mainLayout->addWidget(m_lblClock);

    // 7. 窗口三圆点按钮信号连接：通过 window() 获取所属顶层窗口（ClientWindow），避免强耦合具体类名
    connect(m_btnClose, &QPushButton::clicked, this, [this]() {
        if (window()) {
            window()->close();
        }
    });
    connect(m_btnMinimize, &QPushButton::clicked, this, [this]() {
        if (window()) {
            window()->showMinimized();
        }
    });
    connect(m_btnMaximize, &QPushButton::clicked, this, [this]() {
        if (window()) {
            window()->isMaximized() ? window()->showNormal() : window()->showMaximized();
        }
    });

    // 8. 业务交互信号转发：将分段按钮 ID 还原为 Mode 枚举后发射，主题按钮直接信号转信号
    connect(m_modeGroup, &QButtonGroup::idClicked, this, [this](int id) {
        emit modeChanged(static_cast<Mode>(id));
    });
    connect(m_btnTheme, &QPushButton::clicked, this, &ClientTitleBar::themeToggleRequested);

    // 9. 时钟每秒刷新：启动前先主动调用一次 updateClock()，避免窗口刚显示的前 1 秒时钟为空
    m_clockTimer = new QTimer(this);
    connect(m_clockTimer, &QTimer::timeout, this, &ClientTitleBar::updateClock);
    m_clockTimer->start(1000);
    updateClock();

    // 默认未连接状态（待 ClientWindow 初始化 TcpClient 后调用 setTcpStatus 更新）
    setTcpStatus(false);
}

/**
 * @brief 更新 TCP 状态指示灯与状态文字，并强制刷新动态属性对应的 QSS 样式
 */
void ClientTitleBar::setTcpStatus(bool connected, const QString &endpoint)
{
    // 写入 Qt 动态属性，供 QSS 中 #tcpStatusDot[connected="true"] 等选择器匹配
    m_lblStatusDot->setProperty("connected", connected);
    m_lblStatusText->setProperty("connected", connected);

    if (connected) {
        m_lblStatusText->setText(
            endpoint.isEmpty()
                ? QStringLiteral("TCP 已连接")
                : QStringLiteral("TCP 已连接 %1").arg(endpoint));
    } else {
        m_lblStatusText->setText(QStringLiteral("TCP 未连接"));
    }

    // 关键 Qt 机制：动态属性变更后 Qt 不会自动重新解析 QSS，
    // 必须成对执行 unpolish -> polish 卸载旧样式并重新应用新规则
    m_lblStatusDot->style()->unpolish(m_lblStatusDot);
    m_lblStatusDot->style()->polish(m_lblStatusDot);
    m_lblStatusText->style()->unpolish(m_lblStatusText);
    m_lblStatusText->style()->polish(m_lblStatusText);
}

/**
 * @brief 根据当前主题切换按钮文案：按钮展示的是“点击后要切换到的目标主题”
 */
void ClientTitleBar::setDarkThemeChecked(bool dark)
{
    m_btnTheme->setText(dark ? QStringLiteral("亮色") : QStringLiteral("暗色"));
}

/**
 * @brief 处理标题栏空白区域的鼠标按下事件，发起系统级窗口拖动
 *
 * 注意：子按钮（关闭/模式/主题等）会自行消费鼠标事件，只有点在标题栏背景或
 * 不拦截事件的 QLabel 上时事件才会冒泡到此处，因此不会与按钮点击冲突。
 */
void ClientTitleBar::mousePressEvent(QMouseEvent *event)
{
    // Linux Wayland / X11 原生兼容的窗口拖动：通过 QWindow::startSystemMove() 交由系统合成器接管
    if (event->button() == Qt::LeftButton && window() && window()->windowHandle()) {
        window()->windowHandle()->startSystemMove();
        event->accept();
        return;
    }
    QWidget::mousePressEvent(event);
}

/**
 * @brief 处理标题栏鼠标左键双击事件，在最大化与正常窗口尺寸之间来回切换
 */
void ClientTitleBar::mouseDoubleClickEvent(QMouseEvent *event)
{
    if (event->button() == Qt::LeftButton && window()) {
        window()->isMaximized() ? window()->showNormal() : window()->showMaximized();
        event->accept();
        return;
    }
    QWidget::mouseDoubleClickEvent(event);
}

/**
 * @brief 读取本机当前时间并以 24 小时制（HH:mm:ss）刷新时钟标签
 */
void ClientTitleBar::updateClock()
{
    m_lblClock->setText(QTime::currentTime().toString(QStringLiteral("HH:mm:ss")));
}
