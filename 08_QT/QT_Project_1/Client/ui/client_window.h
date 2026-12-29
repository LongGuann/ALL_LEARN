/**
 * @file client_window.h
 * @brief FaceGate 客户端主窗口（ClientWindow）声明
 *
 * 【架构定位】
 * ClientWindow 是客户端程序的界面中枢与业务协调者（Controller + View），负责串联三大子系统：
 *   1. 无边框 UI 层：自定义标题栏（ClientTitleBar）、系统广播条、左侧实时视频与识别反馈卡片、
 *      三个核验主操作按钮、右侧员工自助业务入口与本机操作回执列表，支持亮/暗 QSS 主题与边缘缩放。
 *   2. 端侧视觉层（CameraWorker）：采集摄像头帧并通过 YuNet 进行单人正脸与清晰度前置质检，
 *      防止模糊、无人或多人画面浪费服务端 SFace 算力与网络带宽。
 *   3. 网络通信层（TcpClient）：维护与 AttendanceServer 的 TCP 长连接、心跳与断线重连，
 *      发送刷脸核验与自助审批申请，接收服务端实时裁决结果与系统广播。
 */

#ifndef CLIENT_UI_CLIENT_WINDOW_H
#define CLIENT_UI_CLIENT_WINDOW_H

#include "camera/camera_worker.h"
#include "network/tcp_client.h"
#include "ui/self_service_dialog.h"
#include "ui/title_bar.h"

#include <QImage>
#include <QJsonObject>
#include <QMainWindow>
#include <QMap>

QT_BEGIN_NAMESPACE
namespace Ui {
class ClientWindow;
}
QT_END_NAMESPACE

// 前置声明：仅以指针成员持有的 Qt 控件与定时器
class QFrame;
class QLabel;
class QListWidget;
class QPushButton;
class QTimer;

/**
 * @brief 员工考勤与门禁终端主窗口
 */
class ClientWindow : public QMainWindow
{
    Q_OBJECT

public:
    /**
     * @brief 构造客户端主窗口，完成无边框配置、UI 搭建、主题应用、摄像头及网络初始化
     * @param parent 父窗口指针（作为顶层主窗口通常为 nullptr）
     */
    explicit ClientWindow(QWidget *parent = nullptr);

    /**
     * @brief 析构主窗口，释放 Qt Designer 生成的 ui 指针
     * @note 其余挂载在 this 对象树下的子控件、CameraWorker、TcpClient、QTimer 由 Qt 自动析构。
     */
    ~ClientWindow() override;

    // --- 外部或内部槽函数可调用的公共 UI 更新接口 ---

    /**
     * @brief 将摄像头最新一帧图像按 HiDPI 居中裁剪方式绘制到视频预览区
     * @param frame RGB 格式的视频帧图像（来自 CameraWorker::frameReady 信号）
     */
    void setVideoFrame(const QImage &frame);

    /**
     * @brief 将 TCP 连接状态同步到顶部自定义标题栏
     * @param connected 是否已连接服务端
     * @param endpoint  服务端地址字符串（如 "127.0.0.1:9000"）
     */
    void setTcpStatus(bool connected, const QString &endpoint = QString());

    /**
     * @brief 更新顶部系统广播栏的滚动/展示文案
     * @param message 待显示的广播内容（可附带服务端时间戳）
     */
    void setBroadcastMessage(const QString &message);

    /**
     * @brief 更新摄像头卡片底部的识别状态反馈条（状态徽章 + 说明文字 + 余弦相似度）
     * @param badgeText 左侧状态徽章短标签（如“就绪”“打卡成功”“门禁拒绝”）
     * @param message   中间详细提示语
     * @param scoreText 右侧相似度指标文本（为空时保持上次显示不变）
     * @param level     徽章语义级别："default" / "success" / "warning" / "error"，用于驱动 QSS 着色
     */
    void setRecognitionFeedback(const QString &badgeText,
                                const QString &message,
                                const QString &scoreText = QString(),
                                const QString &level = QStringLiteral("default"));

    /**
     * @brief 向右侧「本机操作回执」列表顶部插入一条带时间戳的日志记录（最多保留 50 条）
     * @param message 回执或事件描述文本
     */
    void appendReceiptLog(const QString &message);

signals:
    /** @brief 用户点击「上班打卡」按钮时发出（便于外部监听或自动化测试挂钩） */
    void clockInRequested();
    /** @brief 用户点击「下班打卡」按钮时发出 */
    void clockOutRequested();
    /** @brief 用户点击「门禁刷脸开锁」按钮时发出 */
    void gateVerifyRequested();
    /** @brief 终端工作模式切换后向外广播最新模式 */
    void modeChanged(ClientTitleBar::Mode mode);
    /**
     * @brief 用户在自助业务弹窗校验通过并点击提交后发出
     * @param type 自助业务类型
     * @param data 弹窗收集的标准化表单键值对
     */
    void selfServiceSubmitted(SelfServiceDialog::Type type, const QMap<QString, QString> &data);

protected:
    /**
     * @brief 窗口状态变化事件：监听最大化/还原切换，通知 QSS 去掉或恢复外框圆角
     * @param event Qt 通用状态事件
     */
    void changeEvent(QEvent *event) override;

    /**
     * @brief 鼠标按下事件：检测光标是否落在无边框窗口四周缩放热区内，并触发系统原生缩放
     * @param event Qt 鼠标事件
     */
    void mousePressEvent(QMouseEvent *event) override;

    /**
     * @brief 鼠标移动事件：根据光标所处窗口边缘动态切换水平/垂直/对角线缩放光标形状
     * @param event Qt 鼠标事件
     */
    void mouseMoveEvent(QMouseEvent *event) override;

private slots:
    /** @brief 响应标题栏主题切换请求，在亮色与暗色 QSS 之间切换 */
    void onToggleTheme();

    /**
     * @brief 响应标题栏模式切换（考勤 / 门禁），调整主操作按钮视觉权重与视频标题
     * @param mode 目标工作模式
     */
    void onModeChanged(ClientTitleBar::Mode mode);

    /**
     * @brief 打开指定类型的员工自助业务模态弹窗，接管拍照/选图信号并在确认后发往服务端
     * @param type 业务弹窗类型（入职注册 / 请假 / 离职 / 出差备用金）
     */
    void onOpenSelfService(SelfServiceDialog::Type type);

    /**
     * @brief 响应摄像头或 YuNet 初始化/采集错误，在界面反馈条和回执列表中提示用户
     * @param message 错误描述
     */
    void onCameraError(const QString &message);

    /**
     * @brief 响应 CameraWorker 每帧产出的端侧人脸质检状态
     * @param status    质检状态枚举（Valid / TooSmall / MultipleFaces / NoFace / ModelMissing / NoCamera）
     * @param faceCount 当前帧检测到的人脸数量
     * @param score     主目标人脸检测置信度（0.0 ~ 1.0）
     * @param hint      面向用户的实时引导提示语
     */
    void onFaceStatusChanged(CameraWorker::FaceQualityStatus status,
                             int faceCount,
                             float score,
                             const QString &hint);

    /**
     * @brief 响应 TcpClient 连接状态变化，更新标题栏并在状态真正跳变时记录一次回执日志
     * @param connected 当前是否已连接
     * @param endpoint  服务端地址（host:port）
     */
    void onTcpConnectionStateChanged(bool connected, const QString &endpoint);

    /**
     * @brief 响应服务端推送的系统广播消息，刷新顶部广播栏并记入回执列表
     * @param content   广播正文
     * @param createdAt 服务端发送时间字符串
     */
    void onBroadcastReceived(const QString &content, const QString &createdAt);

    /**
     * @brief 响应服务端返回的刷脸核验结果（FaceVerifyResp），解析状态码、相似度与回执文案
     * @param resp 服务端返回的 JSON 业务载荷
     */
    void onFaceVerifyRespReceived(const QJsonObject &resp);

    /**
     * @brief 响应服务端返回的自助业务受理回执（ApplySubmitResp），展示申请单号与结果
     * @param resp 服务端返回的 JSON 业务载荷
     */
    void onApplySubmitRespReceived(const QJsonObject &resp);

    /**
     * @brief 响应 TcpClient 底层网络错误，进行相同错误去重后追加到回执日志
     * @param message 错误信息
     */
    void onTcpError(const QString &message);

private:
    /** @brief 用代码构建整个客户端无边框界面布局，并连接界面内部按钮信号 */
    void buildUi();
    /** @brief 创建 CameraWorker、连接视频/质检/错误信号，加载 YuNet 并启动采集 */
    void initCamera();
    /** @brief 创建 TcpClient、读取环境变量配置服务端地址端口、连接网络信号并发起建连 */
    void initNetwork();
    /**
     * @brief 从 Qt 资源系统加载亮色或暗色 QSS 样式表并应用到整个窗口
     * @param dark true 加载暗色主题，false 加载亮色主题
     */
    void applyTheme(bool dark);
    /**
     * @brief 统一处理「上班打卡 / 下班打卡 / 门禁开锁」三类刷脸核验请求的抓拍、校验与发送
     * @param type        协议消息类型（FaceClockInReq / FaceClockOutReq / FaceGateVerifyReq）
     * @param actionLabel 操作中文名，用于回执日志与提示展示
     */
    void handleFaceAction(common::MsgType type, const QString &actionLabel);
    /**
     * @brief 动态切换某个主操作按钮的主/次视觉样式（包含按钮自身与内部双行 QLabel）
     * @param btn     目标操作按钮
     * @param primary true 切换为主按钮强调样式，false 切换为次级按钮样式
     */
    void setActionButtonPrimary(QPushButton *btn, bool primary);
    /**
     * @brief 边缘命中测试：判断光标局部坐标是否处于无边框窗口四周 kResizeMargin 缩放热区内
     * @param pos 光标在 ClientWindow 内的局部坐标
     * @return 命中的窗口边缘位掩码（可同时包含水平与垂直边缘形成四角缩放）；最大化时返回空
     */
    Qt::Edges hitTestEdges(const QPoint &pos) const;

    // --- UI 模板指针与运行态标志 ---
    Ui::ClientWindow *ui = nullptr;                                ///< Qt Designer 生成的基础 UI 壳指针
    bool m_darkTheme = false;                                      ///< 当前是否启用暗色主题
    bool m_lastTcpConnected = false;                               ///< 上一次记录日志时的 TCP 连接状态（用于日志去重）
    bool m_hasLoggedTcpState = false;                              ///< 是否已记录过首次 TCP 连接状态
    QString m_lastTcpError;                                        ///< 最近一次记录的 TCP 错误文案（防止断线重连刷屏）
    ClientTitleBar::Mode m_currentMode = ClientTitleBar::Mode::Attendance; ///< 当前选中的终端工作模式

    // --- 核心业务工作对象与防闪烁保持定时器 ---
    CameraWorker *m_cameraWorker = nullptr; ///< 摄像头采集与 YuNet 端侧人脸质检工作对象
    TcpClient *m_tcpClient = nullptr;       ///< TCP 长连接、心跳与协议收发客户端
    QTimer *m_resultHoldTimer = nullptr;    ///< 反馈结果保持定时器（4.5s 内不被高频人脸检测提示覆盖）

    // --- 窗口根容器与顶部标题栏 ---
    QFrame *m_rootFrame = nullptr;       ///< 无边框窗口圆角背景根容器（承担 QSS 圆角与阴影/边框）
    ClientTitleBar *m_titleBar = nullptr; ///< 顶部自定义标题栏

    // --- 广播条、实时摄像头预览与底部识别反馈区控件 ---
    QLabel *m_lblBroadcast = nullptr;    ///< 系统广播内容显示标签
    QLabel *m_lblVideoTitle = nullptr;   ///< 摄像头卡片左上角标题（随考勤/门禁模式动态变化）
    QLabel *m_lblDetectorHint = nullptr; ///< 摄像头卡片右上角 YuNet 端侧检测实时状态
    QLabel *m_lblVideoPreview = nullptr; ///< 摄像头实时画面显示区
    QLabel *m_lblRecBadge = nullptr;     ///< 识别结果状态徽章（通过 level 动态属性切换绿/黄/红/默认色）
    QLabel *m_lblRecMessage = nullptr;   ///< 识别结果或实时引导说明文字
    QLabel *m_lblRecScore = nullptr;     ///< 等宽字体显示的 SFace 余弦相似度与阈值对比

    // --- 左侧底部三个核心人脸核验操作按钮 ---
    QPushButton *m_btnClockIn = nullptr;    ///< 上班打卡按钮
    QPushButton *m_btnClockOut = nullptr;   ///< 下班打卡按钮
    QPushButton *m_btnGateVerify = nullptr; ///< 门禁刷脸开锁按钮

    // --- 右侧底部本机操作回执日志列表 ---
    QListWidget *m_listLogs = nullptr; ///< 按时间倒序展示的本机事件与服务端回执列表
};

#endif // CLIENT_UI_CLIENT_WINDOW_H
