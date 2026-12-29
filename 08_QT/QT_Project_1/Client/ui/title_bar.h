/**
 * @file title_bar.h
 * @brief 客户端无边框窗口的自定义顶部标题栏组件声明
 *
 * 【架构定位】
 * ClientWindow 启用了 Qt::FramelessWindowHint 隐藏操作系统原生标题栏，
 * 本组件作为其顶部的统一控制条，负责承担：
 *   1. 窗口基础控制（关闭 / 最小化 / 最大化还原、鼠标左键拖拽移动、双击最大化）；
 *   2. 全局运行态展示（TCP 连接状态灯与服务端地址、等宽实时时钟）；
 *   3. 终端工作模式切换（考勤模式 / 门禁模式互斥分段按钮）与亮/暗主题切换入口。
 *
 * 【通信方式】
 * 组件自身不直接持有网络或业务对象，通过信号（modeChanged / themeToggleRequested）
 * 向上通知 ClientWindow，再由 ClientWindow 调用公共方法（setTcpStatus / setDarkThemeChecked）
 * 将最新状态同步回界面，实现视图与业务的解耦。
 */

#ifndef CLIENT_UI_TITLE_BAR_H
#define CLIENT_UI_TITLE_BAR_H

#include <QWidget>

// 前置声明：仅使用指针成员，减少头文件依赖并加快编译速度
class QButtonGroup;
class QLabel;
class QPushButton;
class QTimer;

/**
 * @brief 客户端自定义标题栏控件
 *
 * 作为 ClientWindow 根容器 m_rootFrame 的首个子控件置顶显示，固定高度 50px。
 */
class ClientTitleBar : public QWidget
{
    Q_OBJECT

public:
    /**
     * @brief 终端工作模式枚举
     *
     * 显式指定整数值（0 / 1），以便直接作为 QButtonGroup 的按钮 ID 注册与反解，
     * 避免通过字符串或指针比较判断当前选中的分段按钮。
     */
    enum class Mode {
        Attendance = 0, ///< 考勤模式：主推「上班打卡」按钮，用于员工日常考勤
        AccessGate = 1  ///< 门禁模式：主推「门禁刷脸开锁」按钮，用于通道出入核验
    };

    /**
     * @brief 构造客户端自定义标题栏
     * @param parent 父控件指针（通常为 ClientWindow 中的 m_rootFrame）
     */
    explicit ClientTitleBar(QWidget *parent = nullptr);
    ~ClientTitleBar() override = default;

    /**
     * @brief 更新标题栏右侧的 TCP 连接状态灯与状态文案
     * @param connected true 表示已与服务端建立 TCP 连接，false 表示未连接/已断开
     * @param endpoint  已连接时显示的服务端地址（如 "127.0.0.1:9000"），为空则仅显示“TCP 已连接”
     * @note 由 ClientWindow::setTcpStatus() 调用；内部会更新动态属性并触发 QSS 样式刷新。
     */
    void setTcpStatus(bool connected, const QString &endpoint = QString());

    /**
     * @brief 同步主题切换按钮的显示文字
     * @param dark true 表示当前已处于暗色主题（按钮文案切换为“亮色”以提示可切回亮色），反之显示“暗色”
     * @note 由 ClientWindow::applyTheme() 在每次应用 QSS 主题后调用。
     */
    void setDarkThemeChecked(bool dark);

signals:
    /**
     * @brief 用户点击分段切换按钮改变工作模式时发出
     * @param mode 新选中的工作模式（Mode::Attendance 或 Mode::AccessGate）
     * @note 由 ClientWindow::onModeChanged() 连接处理，用于高亮对应主操作按钮并刷新标题。
     */
    void modeChanged(ClientTitleBar::Mode mode);

    /**
     * @brief 用户点击亮/暗主题切换按钮时发出
     * @note 由 ClientWindow::onToggleTheme() 连接处理，执行全局 QSS 主题加载。
     */
    void themeToggleRequested();

protected:
    /**
     * @brief 鼠标按下事件：在标题栏空白处按住左键时触发系统原生窗口拖拽
     * @param event Qt 鼠标事件对象
     */
    void mousePressEvent(QMouseEvent *event) override;

    /**
     * @brief 鼠标双击事件：左键双击标题栏在最大化与还原窗口状态之间切换
     * @param event Qt 鼠标事件对象
     */
    void mouseDoubleClickEvent(QMouseEvent *event) override;

private slots:
    /**
     * @brief 定时刷新右侧实时时钟标签（HH:mm:ss）
     * @note 由 m_clockTimer 每秒触发一次，也在构造函数中主动调用一次以避免首秒空白。
     */
    void updateClock();

private:
    // --- 左侧窗口控制按钮组（仿 macOS 红/黄/绿三圆点，具体颜色与圆角由 QSS 定义） ---
    QPushButton *m_btnClose = nullptr;    ///< 关闭顶层窗口按钮（#winBtnClose）
    QPushButton *m_btnMinimize = nullptr; ///< 最小化顶层窗口按钮（#winBtnMin）
    QPushButton *m_btnMaximize = nullptr; ///< 最大化/还原顶层窗口按钮（#winBtnMax）

    // --- 标题与 TCP 连接状态指示区 ---
    QLabel *m_lblTitle = nullptr;      ///< 应用名称与终端角色标题文本
    QLabel *m_lblStatusDot = nullptr;  ///< TCP 状态指示圆点（通过动态属性 connected 控制绿/红颜色）
    QLabel *m_lblStatusText = nullptr; ///< TCP 状态说明文字（连接态 + 服务端地址）

    // --- 右侧交互工具区：模式分段切换 + 主题按钮 + 实时时钟 ---
    QButtonGroup *m_modeGroup = nullptr;        ///< 互斥按钮组，确保“考勤模式”与“门禁模式”二选一
    QPushButton *m_btnAttendanceMode = nullptr; ///< “考勤模式”可勾选按钮
    QPushButton *m_btnAccessMode = nullptr;     ///< “门禁模式”可勾选按钮
    QPushButton *m_btnTheme = nullptr;          ///< 亮/暗主题一键切换按钮
    QLabel *m_lblClock = nullptr;               ///< 等宽字体实时电子时钟标签
    QTimer *m_clockTimer = nullptr;             ///< 1000ms 周期定时器，驱动时钟每秒刷新
};

#endif // CLIENT_UI_TITLE_BAR_H
