/**
 * @file tcp_client.h
 * @brief 客户端 TCP 长连接通信与协议收发管理器声明。
 *
 * 架构角色：
 * 位于 `ClientWindow`（UI 表现层）与 `common::Protocol`（二进制帧协议层）之间，
 * 将底层的 `QTcpSocket` 字节流收发、粘包/半包拆包、定时心跳保活、断线自动重连以及
 * 各业务 JSON 字段拼装完全封装起来，向 UI 层暴露语义清晰的“业务发送方法 + 业务响应信号”。
 */

#ifndef CLIENT_NETWORK_TCP_CLIENT_H
#define CLIENT_NETWORK_TCP_CLIENT_H

#include "common/protocol.h"

#include <QByteArray>
#include <QJsonObject>
#include <QObject>
#include <QString>
#include <QTcpSocket>

class QTimer;

/**
 * @brief 客户端 TCP 协议通信类（支持长连接保活与断线自动重连）。
 *
 * 状态流转概要：
 * - `connectToServer()` 开启自动重连并主动建连；
 * - 连接成功后（`onConnected`）停重连定时器、启动心跳定时器，并立即发首个心跳；
 * - 发生断连或 Socket 异常时（`onDisconnected` / `onSocketError`），若非用户主动断开或析构，
 *   则启动单次重连定时器（`m_reconnectTimer`）延迟重试；
 * - `disconnectFromServer()` 或析构时关闭自动重连标志，确保不再私自重连或向正在销毁的 UI 发信号。
 */
class TcpClient : public QObject
{
    Q_OBJECT

public:
    /**
     * @brief 构造 TCP 客户端对象，初始化内部 Socket、心跳/重连定时器并绑定信号槽。
     * @param parent Qt 父对象指针，用于父子对象树自动内存管理。
     */
    explicit TcpClient(QObject *parent = nullptr);

    /**
     * @brief 析构函数：置位关闭标志、停定时器、断开 Socket 信号并立即中止连接，防止析构期回调崩溃。
     */
    ~TcpClient() override;

    /**
     * @brief 连接到指定服务端地址与端口，并开启断线自动重连。
     * @param host 服务端 IP 或主机名；为空时回退到 `common::kDefaultServerHost`。
     * @param port 服务端端口；为 0 时回退到 `common::kDefaultServerPort`。
     */
    void connectToServer(const QString &host, quint16 port);

    /**
     * @brief 主动断开与服务端的连接，并关闭自动重连。
     */
    void disconnectFromServer();

    /**
     * @brief 查询当前 TCP 连接是否处于已建立（`ConnectedState`）状态。
     * @return `true` 表示当前在线可发送报文。
     */
    bool isConnected() const;

    /**
     * @brief 返回当前目标服务端的 `"host:port"` 格式化端点字符串，用于 UI 状态栏显示。
     * @return 形如 `"127.0.0.1:8888"` 的端点文本。
     */
    QString endpoint() const;

    /**
     * @brief 获取本考勤终端的唯一标识（默认取环境变量 `FACEGATE_CLIENT_ID`，缺省为 `"client-01"`）。
     * @return 终端标识字符串。
     */
    QString clientId() const { return m_clientId; }

    /**
     * @brief 设置本考勤终端标识（随刷脸请求上报给服务端，便于区分不同门口/楼层终端）。
     * @param clientId 新的终端标识字符串。
     */
    void setClientId(const QString &clientId) { m_clientId = clientId; }

    /**
     * @brief 通用 JSON 协议发送接口：编码为二进制协议帧并写入 `QTcpSocket`。
     * @param type 应用层消息类型枚举。
     * @param obj  待发送的 JSON 对象。
     * @return `true` 表示已完整写入发送缓冲区；`false` 表示未连接或写入字节数不完整。
     */
    bool sendJson(common::MsgType type, const QJsonObject &obj);

    // ========================================================================
    // 业务发送快捷方法（严格对齐 Server 端解析约定的 JSON 字段名）
    // ========================================================================

    /**
     * @brief 发送刷脸识别请求（上班打卡 / 下班签退 / 门禁核验）。
     * @param type      仅允许 `FaceClockInReq` / `FaceClockOutReq` / `FaceGateVerifyReq`。
     * @param jpegBytes 经 `CameraWorker` 端侧质检后的干净人脸 JPEG 字节流（内部转 Base64 发送）。
     * @return `true` 表示请求帧发送成功。
     */
    bool sendFaceVerify(common::MsgType type, const QByteArray &jpegBytes);

    /**
     * @brief 发送新员工自助入职申请（`ApplyRegisterReq`）。
     * @param name      申请人姓名。
     * @param idCard    18 位身份证号。
     * @param phone     联系电话。
     * @param address   现居/家庭地址。
     * @param jpegBytes 经端侧质检合格的正面人脸照 JPEG 字节流。
     * @return `true` 表示请求帧发送成功。
     */
    bool sendApplyRegister(const QString &name,
                           const QString &idCard,
                           const QString &phone,
                           const QString &address,
                           const QByteArray &jpegBytes);

    /**
     * @brief 发送员工请假申请（`ApplyLeaveReq`）。
     * @param empId     员工工号。
     * @param name      员工姓名。
     * @param leaveType 请假类型（如 事假 / 病假 / 年假）。
     * @param startDate 开始日期（YYYY-MM-DD）。
     * @param endDate   结束日期（YYYY-MM-DD）。
     * @param reason    请假事由说明。
     * @return `true` 表示请求帧发送成功。
     */
    bool sendApplyLeave(const QString &empId,
                        const QString &name,
                        const QString &leaveType,
                        const QString &startDate,
                        const QString &endDate,
                        const QString &reason);

    /**
     * @brief 发送员工离职申请（`ApplyResignReq`）。
     * @param empId     员工工号。
     * @param name      员工姓名。
     * @param leaveDate 预计离职日期（YYYY-MM-DD）。
     * @param reason    离职原因说明。
     * @return `true` 表示请求帧发送成功。
     */
    bool sendApplyResign(const QString &empId,
                         const QString &name,
                         const QString &leaveDate,
                         const QString &reason);

    /**
     * @brief 发送员工出差备用金预支申请（`ApplyAdvanceReq`）。
     * @param empId       员工工号。
     * @param name        员工姓名。
     * @param destination 出差目的地。
     * @param days        预计出差天数。
     * @param amount      申请备用金金额（元）。
     * @param reason      出差事由与用途说明。
     * @return `true` 表示请求帧发送成功。
     */
    bool sendApplyAdvance(const QString &empId,
                          const QString &name,
                          const QString &destination,
                          int days,
                          double amount,
                          const QString &reason);

signals:
    /**
     * @brief TCP 连接状态变化信号，通知 UI 更新顶部在线/离线状态指示灯。
     * @param connected `true` 表示已上线，`false` 表示已断开或连接失败。
     * @param endpoint  当前服务端 `"host:port"` 地址。
     */
    void connectionStateChanged(bool connected, const QString &endpoint);

    /**
     * @brief 收到服务端主动广播的管理员公告，通知 UI 更新顶部滚动公告条。
     * @param content   公告正文。
     * @param createdAt 服务端生成的公告发布时间。
     */
    void broadcastReceived(const QString &content, const QString &createdAt);

    /**
     * @brief 收到人脸识别/考勤核验结果响应（`FaceVerifyResp`），通知 UI 弹窗/面板展示打卡结果。
     * @param resp 服务端返回的 JSON 对象（含 ok、emp_id、name、similarity、status、message 等）。
     */
    void faceVerifyRespReceived(const QJsonObject &resp);

    /**
     * @brief 收到各类自助申请提交回执（`ApplySubmitResp`），通知 UI 展示受理结果与审批单号。
     * @param resp 服务端返回的 JSON 对象（含 ok、request_id、message 等）。
     */
    void applySubmitRespReceived(const QJsonObject &resp);

    /**
     * @brief 网络连接、发送、协议解包或 JSON 解析发生异常时发出，供 UI 记录错误提示。
     * @param message 中文错误描述。
     */
    void errorOccurred(const QString &message);

private slots:
    /**
     * @brief 响应 `QTcpSocket::connected`：切换为在线态，启动心跳并立即发送首次保活包。
     */
    void onConnected();

    /**
     * @brief 响应 `QTcpSocket::disconnected`：停止心跳、清空残留半包缓冲并按需调度自动重连。
     */
    void onDisconnected();

    /**
     * @brief 响应 `QTcpSocket::readyRead`：追加字节流到接收缓冲，循环拆出所有完整协议帧。
     */
    void onReadyRead();

    /**
     * @brief 响应 `QTcpSocket::errorOccurred`：上报网络错误并按需触发延迟重连。
     * @param socketError Qt 底层 Socket 错误码（具体可读信息由 `m_socket->errorString()` 提供）。
     */
    void onSocketError(QAbstractSocket::SocketError socketError);

    /**
     * @brief 响应心跳定时器超时：向服务端发送携带毫秒时间戳的 `Heartbeat` 保活帧。
     */
    void onHeartbeatTimeout();

    /**
     * @brief 响应单次重连定时器超时：在未连接且允许自动重连时重新发起 `connectToHost()`。
     */
    void onReconnectTimeout();

private:
    /**
     * @brief 业务报文路由器：根据 `Packet::type` 解析 JSON 并分发到对应的 UI 信号。
     * @param pkt 由 `Protocol::tryDecode()` 拆出的一帧完整数据包。
     */
    void handlePacket(const common::Packet &pkt);

    /**
     * @brief 在允许自动重连且未处于析构期时启动单次重连定时器（防重复启动）。
     */
    void scheduleReconnect();

    // --- Qt 网络与定时器组件（全部以 this 为父对象托管生命周期） ---
    QTcpSocket *m_socket = nullptr;         ///< 底层异步非阻塞 TCP 套接字
    QTimer *m_heartbeatTimer = nullptr;     ///< 周期性心跳定时器（每 kHeartbeatIntervalMs 触发）
    QTimer *m_reconnectTimer = nullptr;     ///< 单次断线重连延迟定时器（singleShot）

    // --- 协议流缓冲与连接配置 ---
    QByteArray m_recvBuffer;                ///< 累积接收字节缓冲区（用于解决 TCP 粘包与半包）
    QString m_host;                         ///< 目标服务端地址
    quint16 m_port = 0;                     ///< 目标服务端端口
    QString m_clientId;                     ///< 当前终端设备编号

    // --- 连接状态机控制标志 ---
    bool m_autoReconnect = true;            ///< 是否在异常断开后自动重连（用户主动断开时置 false）
    bool m_shuttingDown = false;            ///< 析构保护标志：置 true 后屏蔽所有断连信号与重连调度
};

#endif // CLIENT_NETWORK_TCP_CLIENT_H
