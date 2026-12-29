/**
 * @file server_window.h
 * @brief 服务端主管理窗口（ServerWindow）的类声明。
 *
 * 【在 Server 架构中的角色】
 * ServerWindow 既是管理员操作控制台的顶层 UI 容器，也是整个服务端后端组件的“组合根”
 * （Composition Root）：
 * 1. 生命周期管理：直接持有 DatabaseManager 与 FaceEngine 值成员，并堆创建 TcpServer；
 *    析构时严格按 `TcpServer -> DatabaseManager -> UI` 顺序 teardown，确保后台线程池全部
 *    退出后再销毁被其引用的数据库与 AI 引擎；
 * 2. 四卡片仪表盘布局：
 *    - 上左（8 份）：四标签页待办审批队列（入职注册 / 请假申请 / 离职申请 / 出差备用金）；
 *    - 上右（4 份）：全员广播通知面板（含历史列表）+ 本地 SFace 余弦阈值调节滑块；
 *    - 下左（4 份）：考勤日历（点击任意日期联动刷新右侧考勤表）；
 *    - 下右（8 份）：员工档案与选中日期考勤明细表（含正常/异常/缺勤统计徽章）；
 * 3. 无边框体验：结合 WA_TranslucentBackground 与边缘命中测试（hitTestEdges）支持无边框
 *    圆角外观与八向窗口拖拽缩放。
 */

#ifndef SERVER_UI_SERVER_WINDOW_H
#define SERVER_UI_SERVER_WINDOW_H

#include "db/database_manager.h"
#include "face/face_engine.h"

#include <QDate>
#include <QMainWindow>

#include <functional>

QT_BEGIN_NAMESPACE
namespace Ui {
class ServerWindow;
}
QT_END_NAMESPACE

class QCalendarWidget;
class QFrame;
class QLabel;
class QListWidget;
class QPushButton;
class QSlider;
class QTabWidget;
class QTableWidget;
class QTextEdit;
class ServerTitleBar;
class TcpServer;

/**
 * @class ServerWindow
 * @brief 人脸考勤后台管理服务器主窗口，统筹 UI 交互、审批工作流与后端服务装配。
 */
class ServerWindow : public QMainWindow
{
    Q_OBJECT

public:
    /**
     * @brief 构造服务端主窗口，依次完成无边框配置、UI 构建、默认亮色主题加载与后端初始化。
     * @param parent 可选父窗口指针。
     */
    explicit ServerWindow(QWidget *parent = nullptr);

    /**
     * @brief 析构函数：严格先停止并销毁 TcpServer（等待线程池退出），再关闭数据库与释放 UI。
     */
    ~ServerWindow() override;

    /**
     * @brief 更新标题栏 TCP 监听状态与在线客户端数（连接到 TcpServer::listenStateChanged）。
     * @param listening     是否正在监听。
     * @param endpoint      监听地址与端口字符串。
     * @param onlineClients 当前在线终端数量。
     */
    void setListenStatus(bool listening, const QString &endpoint = QString(), int onlineClients = 0);

    /**
     * @brief 更新标题栏人脸特征库人数（连接到 TcpServer::galleryCountChanged）。
     * @param count 在职员工特征库总数。
     */
    void setGalleryCount(int count);

    /**
     * @brief 更新右下角考勤明细表顶部的三枚汇总统计徽章。
     * @param normalCount      当日正常人数。
     * @param leaveOrLateCount 当日请假/迟到/早退合计人数。
     * @param absentCount      当日缺勤人数。
     */
    void setDailyStats(int normalCount, int leaveOrLateCount, int absentCount);

    /**
     * @brief 更新四个审批队列 Tab 页标题上的待办角标计数。
     * @param regCnt     待审入职注册数。
     * @param leaveCnt   待审请假数。
     * @param resignCnt  待审离职数。
     * @param advanceCnt 待审备用金数。
     */
    void updateApprovalTabCounts(int regCnt, int leaveCnt, int resignCnt, int advanceCnt);

    // --- 表格控件只读访问器（便于集成测试或外部模块检索表格内容） ---
    /// 获取入职注册待审表格指针。
    QTableWidget *registerApprovalTable() const { return m_tblRegister; }
    /// 获取请假申请待审表格指针。
    QTableWidget *leaveApprovalTable() const { return m_tblLeave; }
    /// 获取离职申请待审表格指针。
    QTableWidget *resignApprovalTable() const { return m_tblResign; }
    /// 获取出差备用金待审表格指针。
    QTableWidget *advanceApprovalTable() const { return m_tblAdvance; }
    /// 获取员工档案与当日考勤明细表格指针。
    QTableWidget *employeeTable() const { return m_tblEmployees; }

signals:
    /// 管理员成功发送全员广播后发出（携带广播正文，便于外部监听扩展）。
    void broadcastRequested(const QString &content);
    /// 管理员拖动滑块修改 SFace 余弦相似度阈值时发出（携带新阈值）。
    void sfaceThresholdChanged(double threshold);
    /// 管理员在考勤日历上点击选中某个日期时发出（携带所选日期）。
    void attendanceDateSelected(const QDate &date);

protected:
    /**
     * @brief 监听窗口最大化状态变化，同步更新 rootFrame 的 "maximized" 动态属性以切换直角/圆角。
     * @param event Qt 状态变化事件。
     */
    void changeEvent(QEvent *event) override;

    /**
     * @brief 监听窗口边缘左键按下事件，触发 Qt6 原生系统缩放（startSystemResize）。
     * @param event 鼠标按下事件。
     */
    void mousePressEvent(QMouseEvent *event) override;

    /**
     * @brief 监听鼠标移动事件，在窗口四边与四角实时切换对应的缩放光标形状。
     * @param event 鼠标移动事件。
     */
    void mouseMoveEvent(QMouseEvent *event) override;

private slots:
    /// 响应标题栏主题按钮点击，在亮色与暗色 QSS 之间切换。
    void onToggleTheme();
    /// 响应“广播信息”按钮点击：落库并群发至在线客户端，同时前置插入历史列表。
    void onSendBroadcastClicked();
    /// 响应考勤日历点击事件：将日历选中日期联动同步至右侧考勤明细表。
    void onCalendarDateClicked(const QDate &date);

private:
    /// 纯代码构建自定义标题栏及上下两行四卡片仪表盘布局。
    void buildUi();
    /// 从 Qt 资源文件加载亮色或暗色 QSS 样式表并刷新标题栏主题按钮文案。
    void applyTheme(bool dark);
    /// 装配后端基础设施：解析路径/环境变量、打开 SQLite、加载 AI 模型、启动并连接 TcpServer。
    void initializeBackend();
    /// 按多级候选路径探测 assets/ 资源目录（兼容 build 目录运行与项目根目录运行）。
    QString resolveAssetsDir() const;

    /// 从数据库加载最近 50 条广播历史填充至历史列表。
    void loadBroadcastHistory();
    /// 从数据库刷新四类待审批队列表格并更新各 Tab 标题计数。
    void refreshApprovalTables();
    /// 根据指定日期联表查询全体员工当日考勤，渲染表格并汇总统计徽章。
    void refreshAttendanceTable(const QDate &date);

    // --- 管理员审批操作工作流 ---
    /// 弹出模态预览窗展示入职申请人的原始抓拍人脸照与身份详情。
    void previewRegisterFace(const common::ApprovalRequest &req);
    /// 批准入职申请：查重身份证 -> 提取 128D 特征 -> 写入员工表 -> 刷新内存特征库与界面。
    void approveRegisterRequest(qint64 requestId);
    /// 批准请假申请：事务写入起止日期请假考勤 -> 标记 APPROVED -> 刷新界面。
    void approveLeaveRequest(qint64 requestId);
    /// 批准离职申请：员工状态置 RESIGNED -> 标记 APPROVED -> 刷新内存特征库（立即停用门禁）与界面。
    void approveResignRequest(qint64 requestId);
    /// 批准出差备用金申请：标记 APPROVED 并刷新审批列表。
    void approveAdvanceRequest(qint64 requestId);
    /// 驳回任意类型审批申请：标记 REJECTED 并刷新审批列表。
    void rejectApprovalRequest(qint64 requestId);

    /**
     * @brief 为审批表操作列创建内嵌操作按钮组容器（可选“人脸”预览 + “批准” + “驳回”）。
     * @param parent      父控件（对应审批表）。
     * @param showPreview 是否显示蓝色“人脸”预览按钮（仅入职注册表需要）。
     * @param onPreview   点击“人脸”按钮的回调。
     * @param onApprove   点击“批准”按钮的回调。
     * @param onReject    点击“驳回”按钮的回调。
     * @return 可直接传入 QTableWidget::setCellWidget() 的按钮容器控件。
     */
    QWidget *createActionButtonsWidget(QWidget *parent,
                                       bool showPreview,
                                       const std::function<void()> &onPreview,
                                       const std::function<void()> &onApprove,
                                       const std::function<void()> &onReject);

    /**
     * @brief 创建统一样式与交互行为的只读数据表格（整行单选、隐藏网格与行号）。
     * @param headers 表头列标题列表。
     * @param parent  父控件。
     * @return 初始化完毕的 QTableWidget 指针。
     */
    QTableWidget *createStyledTable(const QStringList &headers, QWidget *parent);

    /**
     * @brief 根据鼠标相对窗口坐标判断当前是否落在可拖拽缩放的边缘热区内。
     * @param pos 窗口局部坐标点。
     * @return 命中的 Qt::Edges 组合（最大化或非边缘区域返回空）。
     */
    Qt::Edges hitTestEdges(const QPoint &pos) const;

    // --- 窗口基础状态与后端组合根成员（注意成员析构顺序与 ~ServerWindow 配合） ---
    Ui::ServerWindow *ui = nullptr; ///< Qt Designer 生成的基础窗体壳指针
    bool m_darkTheme = false;       ///< 当前是否启用暗色主题
    QDate m_selectedDate;           ///< 考勤日历当前选中的查询日期（默认当天）

    DatabaseManager m_db;           ///< 服务端 SQLite 数据访问管理器
    FaceEngine m_faceEngine;        ///< 服务端本地 YuNet + SFace 人脸引擎
    TcpServer *m_tcpServer = nullptr; ///< TCP 网络服务与异步推理调度器

    // --- 无边框外框与标题栏 ---
    QFrame *m_rootFrame = nullptr;          ///< 承载圆角边框与主题背景的根容器
    ServerTitleBar *m_titleBar = nullptr;   ///< 自定义顶部标题栏

    // --- 上半区：左 8 审批队列 + 右 4 广播与推理参数 ---
    QTabWidget *m_approvalTabs = nullptr;   ///< 四类待办审批切换标签页
    QTableWidget *m_tblRegister = nullptr;  ///< Tab 0：入职注册待办表
    QTableWidget *m_tblLeave = nullptr;     ///< Tab 1：请假申请待办表
    QTableWidget *m_tblResign = nullptr;    ///< Tab 2：离职申请待办表
    QTableWidget *m_tblAdvance = nullptr;   ///< Tab 3：出差备用金待办表

    QTextEdit *m_txtBroadcast = nullptr;         ///< 全员广播输入框
    QPushButton *m_btnSendBroadcast = nullptr;   ///< 发送广播按钮
    QListWidget *m_listBroadcastHistory = nullptr; ///< 广播发送历史列表

    QLabel *m_lblThresholdVal = nullptr;    ///< 当前 SFace 余弦阈值数值标签（如 "0.40"）
    QSlider *m_sliderThreshold = nullptr;   ///< 阈值调节滑块（整数 30~60 映射 0.30~0.60）

    // --- 下半区：左 4 考勤日历 + 右 8 员工档案与当日考勤明细表 ---
    QCalendarWidget *m_calendar = nullptr;       ///< 考勤日期选择日历
    QLabel *m_lblSelectedDateTitle = nullptr;    ///< 右侧表格标题（动态嵌入所选日期）
    QLabel *m_lblStatNormal = nullptr;           ///< 当日“正常”人数统计徽章
    QLabel *m_lblStatWarning = nullptr;          ///< 当日“请假/迟到”人数统计徽章
    QLabel *m_lblStatAbsent = nullptr;           ///< 当日“缺勤”人数统计徽章
    QTableWidget *m_tblEmployees = nullptr;      ///< 员工档案与当日考勤明细主表
};

#endif // SERVER_UI_SERVER_WINDOW_H
