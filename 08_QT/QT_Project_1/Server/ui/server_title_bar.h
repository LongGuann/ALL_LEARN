/**
 * @file server_title_bar.h
 * @brief 服务端无边框主窗口的自定义顶部标题栏（ServerTitleBar）声明。
 *
 * 【在 Server 架构中的角色】
 * 由于 ServerWindow 采用 Qt::FramelessWindowHint 隐藏系统原生标题栏以实现现代圆角卡片风格，
 * 本组件承担以下职责：
 * 1. 窗口控制：提供 macOS 风格的红/黄/绿三色圆点（关闭、最小化、最大化/还原）及拖拽/双击行为；
 * 2. 服务端运行态总览：实时展示 TCP 监听端点与在线终端数、本地推理模型徽章（YuNet + SFace 128D）
 *    以及当前内存人脸特征库人数；
 * 3. 主题切换入口：点击亮/暗色按钮发射 themeToggleRequested()，交由 ServerWindow 重新加载 QSS。
 */

#ifndef SERVER_UI_SERVER_TITLE_BAR_H
#define SERVER_UI_SERVER_TITLE_BAR_H

#include <QWidget>

class QLabel;
class QPushButton;

/**
 * @class ServerTitleBar
 * @brief 服务端自定义无边框标题栏控件，集成窗口控制、TCP 状态指示灯与主题切换按钮。
 */
class ServerTitleBar : public QWidget
{
    Q_OBJECT

public:
    /**
     * @brief 构造服务端标题栏并搭建水平子控件布局。
     * @param parent 父控件（通常为 ServerWindow::m_rootFrame）。
     */
    explicit ServerTitleBar(QWidget *parent = nullptr);
    ~ServerTitleBar() override = default;

    /**
     * @brief 刷新顶部 TCP 监听状态指示灯及在线客户端数文案。
     * @param listening     服务端是否处于监听状态（驱动 QSS 动态属性 "connected" 变色）。
     * @param endpoint      监听地址与端口字符串（为空时默认展示 "0.0.0.0:8888"）。
     * @param onlineClients 当前在线客户端数量。
     */
    void setListenStatus(bool listening, const QString &endpoint = QString(), int onlineClients = 0);

    /**
     * @brief 更新标题栏右侧显示的内存人脸特征库在职人数。
     * @param count 在职特征库人数。
     */
    void setGalleryCount(int count);

    /**
     * @brief 同步主题切换按钮的文案（暗色模式下显示“亮色”，亮色模式下显示“暗色”）。
     * @param dark 当前是否处于暗色主题。
     */
    void setDarkThemeChecked(bool dark);

signals:
    /// 用户点击主题切换按钮时发出，由 ServerWindow::onToggleTheme() 响应。
    void themeToggleRequested();

protected:
    /**
     * @brief 处理鼠标左键按下事件，调用 Qt6 原生 startSystemMove() 实现跨 X11/Wayland 窗口拖动。
     * @param event 鼠标按下事件对象。
     */
    void mousePressEvent(QMouseEvent *event) override;

    /**
     * @brief 处理鼠标左键双击标题栏空白区域事件，在最大化与正常窗口间切换。
     * @param event 鼠标双击事件对象。
     */
    void mouseDoubleClickEvent(QMouseEvent *event) override;

private:
    // --- 左侧窗口控制圆点按钮 ---
    QPushButton *m_btnClose = nullptr;    ///< 关闭窗口按钮（对应 QSS #winBtnClose）
    QPushButton *m_btnMinimize = nullptr; ///< 最小化按钮（对应 QSS #winBtnMin）
    QPushButton *m_btnMaximize = nullptr; ///< 最大化/还原按钮（对应 QSS #winBtnMax）

    // --- 标题、运行状态指示与主题切换控件 ---
    QLabel *m_lblTitle = nullptr;         ///< 应用主标题文字
    QLabel *m_lblStatusDot = nullptr;     ///< TCP 监听状态指示圆点（通过 dynamic property 切绿/灰）
    QLabel *m_lblStatusText = nullptr;    ///< TCP 监听端点与在线终端数文本
    QLabel *m_lblModelBadge = nullptr;    ///< 本地算法模型标识徽章（YuNet + SFace 128D）
    QLabel *m_lblGalleryCount = nullptr;  ///< 当前特征库人数标签
    QPushButton *m_btnTheme = nullptr;    ///< 亮色/暗色主题切换按钮
};

#endif // SERVER_UI_SERVER_TITLE_BAR_H
