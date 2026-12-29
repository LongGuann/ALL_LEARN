/**
 * @file tcp_server.h
 * @brief 服务端 TCP 网络网关与业务分发器（TcpServer）的接口声明。
 *
 * 【在 Server 架构中的角色】
 * TcpServer 承上启下地连接客户端终端与本地数据库/AI 推理引擎：
 * 1. 网络传输层：基于 QTcpServer 接收多客户端并发长连接，为每个 QTcpSocket 维护独立
 *    接收缓冲区（m_buffers），配合 common::Protocol 处理 TCP 粘包与半包；
 * 2. 异步推理调度：将耗时的人脸特征提取与 1:N 余弦检索派发至 QThreadPool 工作线程执行，
 *    避免阻塞主线程 GUI 与网络事件循环；推理完成后通过 QMetaObject::invokeMethod 切回主线程；
 * 3. 内存特征库缓存：使用 QReadWriteLock 保护在职员工特征快照（m_activeGallery），实现
 *    “读多写少”高并发安全访问（推理线程读快照，审批入职/离职后主线程刷写）；
 * 4. 业务规则执行：在主线程完成考勤防连刷冷却（60s）、迟到/早退判定、自助申请校验与落库，
 *    并通过 Qt 信号通知 ServerWindow 实时刷新界面。
 */

#ifndef SERVER_NETWORK_TCP_SERVER_H
#define SERVER_NETWORK_TCP_SERVER_H

#include "common/app_config.h"
#include "common/protocol.h"
#include "common/types.h"
#include "face/face_engine.h"

#include <QDate>
#include <QDateTime>
#include <QHash>
#include <QHostAddress>
#include <QObject>
#include <QPointer>
#include <QReadWriteLock>
#include <QString>
#include <QVector>

#include <atomic>

class DatabaseManager;
class QTcpServer;
class QTcpSocket;
class QThreadPool;

/**
 * @class TcpServer
 * @brief 服务端 TCP 连接管理、协议分发、异步人脸核验与全员广播的核心控制器。
 */
class TcpServer : public QObject
{
    Q_OBJECT

public:
    /**
     * @brief 构造 TcpServer（借用外部拥有的 DatabaseManager 与 FaceEngine）。
     * @param db         数据库管理器指针（须保证生命周期晚于 TcpServer 析构）。
     * @param faceEngine 人脸推理引擎指针（须保证生命周期晚于 TcpServer 析构）。
     * @param parent     可选 Qt 父对象（通常为 ServerWindow）。
     */
    explicit TcpServer(DatabaseManager *db,
                       FaceEngine *faceEngine,
                       QObject *parent = nullptr);

    /**
     * @brief 析构函数：先标记关闭、断开所有连接并停止监听，最后等待线程池在途任务全部退出。
     */
    ~TcpServer() override;

    /**
     * @brief 在指定地址与端口启动 TCP 服务监听。
     * @param port     监听端口，默认 common::kDefaultServerPort（8888）。
     * @param address  监听网卡地址，默认 QHostAddress::Any（0.0.0.0）。
     * @param errorMsg 可选错误输出参数。
     * @return 监听成功返回 true，失败返回 false 并触发 listenStateChanged(false, ...)。
     */
    bool start(quint16 port = common::kDefaultServerPort,
               const QHostAddress &address = QHostAddress::Any,
               QString *errorMsg = nullptr);

    /**
     * @brief 停止监听并主动断开、清理全部已连接客户端 Socket。
     */
    void stop();

    /**
     * @brief 查询底层 QTcpServer 当前是否正在监听端口。
     * @return 监听中返回 true，否则返回 false。
     */
    bool isListening() const;

    /**
     * @brief 获取当前监听端点展示字符串（如 "0.0.0.0:8888"）。
     * @return 端点字符串；未监听时为空。
     */
    QString listenEndpoint() const { return m_listenEndpoint; }

    /**
     * @brief 获取当前在线客户端连接数量。
     * @return m_buffers 中维护的活跃 Socket 数。
     */
    int onlineClientCount() const;

    /**
     * @brief 设置服务端数据根目录（入职照片将保存在 `<dataDir>/faces/` 下）。
     * @param dataDir 非空目录路径。
     */
    void setDataDir(const QString &dataDir);

    /**
     * @brief 线程安全地更新 SFace 1:N 余弦相似度通过阈值（由界面滑块实时调整）。
     * @param threshold 新阈值（通常在 0.30 ~ 0.60 之间）。
     */
    void setCosineThreshold(double threshold);

    /**
     * @brief 线程安全地读取当前生效的 SFace 余弦相似度阈值。
     * @return 当前阈值。
     */
    double cosineThreshold() const;

    /**
     * @brief 从数据库重新加载全部在职员工人脸特征，更新内存缓存并通知界面。
     * @note 需在主线程调用（访问 m_db）；写入 m_activeGallery 时使用 QWriteLocker 独占加锁。
     */
    void refreshGallery();

    /**
     * @brief 线程安全地查询当前内存特征库中的在职员工人数。
     * @return 特征库人数（使用 QReadLocker 共享读锁）。
     */
    int galleryCount() const;

    /**
     * @brief 将管理员公告写入数据库并广播推送给全部在线 TCP 客户端。
     * @param content      广播正文（自动 trim，不能为空）。
     * @param outCreatedAt 可选输出参数，返回服务端生成的发送时间戳。
     * @param errorMsg     可选错误输出参数。
     * @return 校验与落库成功返回 true，否则返回 false。
     */
    bool broadcastMessage(const QString &content,
                          QString *outCreatedAt = nullptr,
                          QString *errorMsg = nullptr);

signals:
    /// 监听状态或在线客户端数量发生变化时触发（ServerWindow 连接至标题栏状态指示器）。
    void listenStateChanged(bool listening, const QString &endpoint, int onlineClients);
    /// 内存人脸特征库人数刷新时触发（ServerWindow 连接至标题栏“特征库: N 人”标签）。
    void galleryCountChanged(int count);
    /// 收到新的客户端审批申请并入库后触发（ServerWindow 据此刷新四类待办审批表）。
    void approvalRequestsUpdated();
    /// 有员工成功完成上下班考勤打卡并落库后触发（携带考勤日期，供界面按需刷新当日表）。
    void attendanceUpdated(const QDate &date);
    /// 全员广播成功落库并推送后触发（携带广播内容与时间戳）。
    void broadcastSent(const QString &content, const QString &createdAt);
    /// 输出服务端关键运行日志（可用于后续日志面板扩展）。
    void logMessage(const QString &msg);

private slots:
    /// QTcpServer::newConnection 槽函数：接入所有排队等待的新客户端连接。
    void onNewConnection();
    /// QTcpSocket::readyRead 槽函数：读取字节流并循环拆包分发业务报文。
    void onSocketReadyRead();
    /// QTcpSocket::disconnected 槽函数：清理断线客户端缓冲区并更新在线数。
    void onSocketDisconnected();

private:
    /// 按协议消息类型（MsgType）将完整 Packet 路由至对应的业务处理函数。
    void handlePacket(QTcpSocket *socket, const common::Packet &packet);

    /// 处理客户端心跳包：回复携带服务端当前毫秒时间戳的 Heartbeat 帧。
    void handleHeartbeat(QTcpSocket *socket, const QByteArray &payload);

    /// 处理三类人脸核验请求（上班打卡/下班打卡/门禁核验）：解析图像并投递至线程池异步推理。
    void handleFaceVerifyReq(QTcpSocket *socket, common::MsgType msgType, const QByteArray &payload);

    /**
     * @brief 在主线程收尾异步人脸核验结果：二次校验在职状态、执行考勤规则并回包。
     * @param sockPtr    通过 QPointer 弱引用保护的客户端 Socket（防止异步期间断线悬空）。
     * @param msgType    原始请求类型（决定走门禁、上班还是下班分支）。
     * @param extractOk  特征提取是否成功。
     * @param extractErr 特征提取失败时的错误提示。
     * @param matchRes   1:N 余弦比对结果。
     * @param threshold  本次推理实际使用的阈值快照。
     */
    void finalizeFaceVerify(const QPointer<QTcpSocket> &sockPtr,
                            common::MsgType msgType,
                            bool extractOk,
                            const QString &extractErr,
                            const FaceEngine::MatchResult &matchRes,
                            double threshold);

    /// 处理自助入职注册申请：校验格式与重复身份证、保存人脸照片到磁盘并写入待审批表。
    void handleApplyRegisterReq(QTcpSocket *socket, const QByteArray &payload);
    /// 处理自助请假申请：校验日期区间与在职身份后写入待审批表。
    void handleApplyLeaveReq(QTcpSocket *socket, const QByteArray &payload);
    /// 处理自助离职申请：校验预计离职日与在职身份后写入待审批表。
    void handleApplyResignReq(QTcpSocket *socket, const QByteArray &payload);
    /// 处理出差备用金申请：校验天数/金额与在职身份后写入待审批表。
    void handleApplyAdvanceReq(QTcpSocket *socket, const QByteArray &payload);

    /// 将 JSON 对象按自定义二进制协议封装并立即写入目标 Socket。
    void sendJson(QTcpSocket *socket, common::MsgType type, const QJsonObject &obj);
    /// 统一发送自助审批提交回执（ApplySubmitResp）。
    void sendApplySubmitResp(QTcpSocket *socket,
                             bool ok,
                             const QString &reqType,
                             qint64 requestId,
                             const QString &message);

    // --- 外部依赖与网络/线程池组件（均由主线程管理生命周期） ---
    DatabaseManager *m_db = nullptr;        ///< 非拥有指针：SQLite 数据访问层
    FaceEngine *m_faceEngine = nullptr;     ///< 非拥有指针：线程安全人脸识别引擎
    QTcpServer *m_server = nullptr;         ///< Qt 底层 TCP 监听服务器（由 Qt 父子机制释放）
    QThreadPool *m_threadPool = nullptr;    ///< 独立线程池：执行耗时的人脸检测与 1:N 比对

    // --- 路径与连接状态 ---
    QString m_dataDir;                      ///< 服务端运行数据目录（存放入职照片等）
    QString m_listenEndpoint;               ///< 当前监听地址:端口文本缓存
    QHash<QTcpSocket *, QByteArray> m_buffers; ///< 每个客户端连接专属的粘包/半包接收缓冲区（仅主线程访问）

    // --- 内存人脸特征库缓存（读写锁保护，支持多线程读快照、主线程刷写） ---
    mutable QReadWriteLock m_galleryLock;            ///< 保护 m_activeGallery 的读写锁
    QVector<common::EmployeeRecord> m_activeGallery; ///< 在职员工特征库缓存

    // --- 原子配置与关机协调标志（主线程与工作线程共享） ---
    std::atomic<double> m_cosineThreshold{common::kDefaultCosineThreshold}; ///< 实时可调的余弦相似度阈值
    std::atomic<bool> m_shuttingDown{false};                                ///< 析构关机标志，拦截在途推理回投

    // --- 业务防重与文件命名状态（仅主线程访问） ---
    QHash<QString, QDateTime> m_lastClockInTime; ///< 记录各工号最近一次成功上班打卡时间（实现 60s 防连刷冷却）
    quint64 m_faceFileSeq = 0;                   ///< 进程内单调递增序号，配合毫秒时间戳确保入职照片文件名唯一
};

#endif // SERVER_NETWORK_TCP_SERVER_H
