/**
 * @file server_title_bar.cpp
 * @brief ServerTitleBar 的具体实现：无边框窗口拖动、QSS 动态属性刷新与状态栏渲染。
 *
 * 【关键 Qt6 实现细节】
 * 1. QSS 动态属性刷新：修改 `setProperty("connected", listening)` 后，Qt 不会自动重新计算
 *    已缓存的样式规则，必须调用 `style()->unpolish(w)` + `style()->polish(w)` 强制重刷；
 * 2. 原生系统拖动：相比传统记录鼠标偏移手动 `move()` 的方式，`QWindow::startSystemMove()`
 *    将拖动权交给桌面合成器，在 Linux Wayland 与 X11 下均可无缝工作且支持边缘贴靠分屏。
 */

#include "ui/server_title_bar.h"

#include <QHBoxLayout>
#include <QLabel>
#include <QMouseEvent>
#include <QPushButton>
#include <QStyle>
#include <QWindow>

ServerTitleBar::ServerTitleBar(QWidget *parent)
    : QWidget(parent)
{
    // objectName 与 theme_light.qss / theme_dark.qss 中的 #titleBar 选择器一一对应
    setObjectName(QStringLiteral("titleBar"));
    setFixedHeight(50);

    auto *mainLayout = new QHBoxLayout(this);
    mainLayout->setContentsMargins(16, 8, 16, 8);
    mainLayout->setSpacing(10);

    // 1. 左侧窗口控制圆点（红/黄/绿配色与圆角由 QSS 通过 objectName 控制）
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

    // 2. 服务端主标题文字
    m_lblTitle = new QLabel(QStringLiteral("FaceGate Server — 人脸考勤后台管理服务器"), this);
    m_lblTitle->setObjectName(QStringLiteral("titleText"));
    mainLayout->addWidget(m_lblTitle);

    // 弹性空白将右侧状态区与按钮推至标题栏最右端
    mainLayout->addStretch();

    // 3. TCP 监听状态指示灯 + 端点/在线数文本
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

    // 4. 本地 AI 模型标签 + 在职特征库人数 + 主题切换按钮
    m_lblModelBadge = new QLabel(QStringLiteral("YuNet + SFace 128D"), this);
    m_lblModelBadge->setObjectName(QStringLiteral("monoBadge"));
    mainLayout->addWidget(m_lblModelBadge);

    m_lblGalleryCount = new QLabel(QStringLiteral("特征库: 0 人"), this);
    m_lblGalleryCount->setObjectName(QStringLiteral("monoMutedLabel"));
    mainLayout->addWidget(m_lblGalleryCount);

    m_btnTheme = new QPushButton(QStringLiteral("暗色"), this);
    m_btnTheme->setObjectName(QStringLiteral("themeSwitchBtn"));
    m_btnTheme->setCursor(Qt::PointingHandCursor);
    mainLayout->addWidget(m_btnTheme);

    // 5. 绑定窗口控制动作（通过 window() 动态获取所属顶层 QMainWindow，降低与宿主窗口的耦合）
    connect(m_btnClose, &QPushButton::clicked, this, [this]() {
        if (window()) window()->close();
    });
    connect(m_btnMinimize, &QPushButton::clicked, this, [this]() {
        if (window()) window()->showMinimized();
    });
    connect(m_btnMaximize, &QPushButton::clicked, this, [this]() {
        if (window()) window()->isMaximized() ? window()->showNormal() : window()->showMaximized();
    });
    connect(m_btnTheme, &QPushButton::clicked, this, &ServerTitleBar::themeToggleRequested);

    // 初始化为未监听状态，等待后端 TcpServer 启动后回调更新
    setListenStatus(false);
}

void ServerTitleBar::setListenStatus(bool listening, const QString &endpoint, int onlineClients)
{
    // 更新动态属性以匹配 QSS 中的 `[connected="true"]` / `[connected="false"]` 选择器
    m_lblStatusDot->setProperty("connected", listening);
    m_lblStatusText->setProperty("connected", listening);

    if (listening) {
        m_lblStatusText->setText(
            QStringLiteral("监听 %1 (%2 终端在线)")
                .arg(endpoint.isEmpty() ? QStringLiteral("0.0.0.0:8888") : endpoint)
                .arg(onlineClients));
    } else {
        m_lblStatusText->setText(QStringLiteral("服务未启动监听"));
    }

    // 强制 Qt 重新解析样式表，使动态属性引发的颜色切换立即生效
    m_lblStatusDot->style()->unpolish(m_lblStatusDot);
    m_lblStatusDot->style()->polish(m_lblStatusDot);
    m_lblStatusText->style()->unpolish(m_lblStatusText);
    m_lblStatusText->style()->polish(m_lblStatusText);
}

void ServerTitleBar::setGalleryCount(int count)
{
    m_lblGalleryCount->setText(QStringLiteral("特征库: %1 人").arg(count));
}

void ServerTitleBar::setDarkThemeChecked(bool dark)
{
    // 按钮文字始终指示“点击后将切换到的目标主题”
    m_btnTheme->setText(dark ? QStringLiteral("亮色") : QStringLiteral("暗色"));
}

void ServerTitleBar::mousePressEvent(QMouseEvent *event)
{
    // 委托窗口管理器执行原生拖动（兼容 Wayland 与 X11）
    if (event->button() == Qt::LeftButton && window() && window()->windowHandle()) {
        window()->windowHandle()->startSystemMove();
        event->accept();
        return;
    }
    QWidget::mousePressEvent(event);
}

void ServerTitleBar::mouseDoubleClickEvent(QMouseEvent *event)
{
    // 双击标题栏空白处切换窗口最大化 / 还原
    if (event->button() == Qt::LeftButton && window()) {
        window()->isMaximized() ? window()->showNormal() : window()->showMaximized();
        event->accept();
        return;
    }
    QWidget::mouseDoubleClickEvent(event);
}
