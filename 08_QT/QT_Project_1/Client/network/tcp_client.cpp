/**
 * @file tcp_client.cpp
 * @brief 客户端 TCP 长连接通信与协议收发管理器实现。
 *
 * 核心实现机制说明：
 * 1. Qt 父子对象树管理：`m_socket`、`m_heartbeatTimer`、`m_reconnectTimer` 均挂在 `this` 下，
 *    析构时通过 `m_shuttingDown = true` + `m_socket->disconnect(this)` + `abort()` 避免退出期触发游离槽。
 * 2. 心跳/重连状态机：
 *    - 建连成功 (`onConnected`) -> 停重连、清缓冲、启周期心跳、发首包心跳；
 *    - 异常断连 (`onDisconnected` / `onSocketError`) -> 停心跳、清残包、触发单次延迟重连 (`singleShot`)；
 *    - 主动断开 (`disconnectFromServer`) -> `m_autoReconnect = false`，不再自动重试。
 * 3. 粘包与半包处理：`onReadyRead` 将新字节追加到 `m_recvBuffer` 后，用 `while (Protocol::tryDecode(...))`
 *    连续消费所有完整帧，末尾未收齐的半包会安全留在缓冲中等待下次到达。
 */

#include "network/tcp_client.h"

#include "common/app_config.h"

#include <QDateTime>
#include <QJsonDocument>
#include <QTimer>

// 构造函数：初始化默认地址、终端 ID、Socket 与双定时器（周期心跳 + 单次重连）
TcpClient::TcpClient(QObject *parent)
    : QObject(parent)
    , m_socket(new QTcpSocket(this))
    , m_heartbeatTimer(new QTimer(this))
    , m_reconnectTimer(new QTimer(this))
    , m_host(QString::fromLatin1(common::kDefaultServerHost))
    , m_port(common::kDefaultServerPort)
    , m_clientId(qEnvironmentVariable("FACEGATE_CLIENT_ID", QStringLiteral("client-01")))
{
    // 心跳定时器周期运行；重连定时器设为 singleShot（单次触发），
    // 防止上一次 connectToHost 还在握手超时期间就叠加发起下一次重连。
    m_heartbeatTimer->setInterval(common::kHeartbeatIntervalMs);
    m_reconnectTimer->setInterval(common::kReconnectIntervalMs);
    m_reconnectTimer->setSingleShot(true);

    // 绑定异步 TCP 状态与可读事件
    connect(m_socket, &QTcpSocket::connected, this, &TcpClient::onConnected);
    connect(m_socket, &QTcpSocket::disconnected, this, &TcpClient::onDisconnected);
    connect(m_socket, &QTcpSocket::readyRead, this, &TcpClient::onReadyRead);
    connect(m_socket, &QTcpSocket::errorOccurred, this, &TcpClient::onSocketError);

    // 绑定心跳与重连定时回调
    connect(m_heartbeatTimer, &QTimer::timeout, this, &TcpClient::onHeartbeatTimeout);
    connect(m_reconnectTimer, &QTimer::timeout, this, &TcpClient::onReconnectTimeout);
}

// 析构函数：先进入关闭态并摘除信号，再强制 abort 释放底层文件描述符，防止向已半析构窗口发射信号
TcpClient::~TcpClient()
{
    m_shuttingDown = true;
    m_autoReconnect = false;
    m_heartbeatTimer->stop();
    m_reconnectTimer->stop();
    if (m_socket) {
        m_socket->disconnect(this);
        m_socket->abort();
    }
}

// 主动连接到服务端：重置旧连接/旧半包缓冲并开启自动重连策略
void TcpClient::connectToServer(const QString &host, quint16 port)
{
    m_host = host.isEmpty() ? QString::fromLatin1(common::kDefaultServerHost) : host;
    m_port = (port == 0) ? common::kDefaultServerPort : port;
    m_autoReconnect = true;
    m_shuttingDown = false;

    m_heartbeatTimer->stop();
    m_reconnectTimer->stop();
    m_recvBuffer.clear();

    // 若之前处于连接中/已连接/关闭中状态，先 abort 复位 Socket 再发起新连接
    if (m_socket->state() != QAbstractSocket::UnconnectedState) {
        m_socket->abort();
    }
    m_socket->connectToHost(m_host, m_port);
}

// 主动断开连接：关闭自动重连并优雅发起 TCP FIN 四次挥手
void TcpClient::disconnectFromServer()
{
    m_autoReconnect = false;
    m_heartbeatTimer->stop();
    m_reconnectTimer->stop();
    m_recvBuffer.clear();

    if (m_socket->state() != QAbstractSocket::UnconnectedState) {
        m_socket->disconnectFromHost();
    }
}

// 判断当前底层 Socket 是否已完成三次握手处于在线态
bool TcpClient::isConnected() const
{
    return m_socket && m_socket->state() == QAbstractSocket::ConnectedState;
}

// 拼接可读的服务端地址字符串（供状态栏与错误日志展示）
QString TcpClient::endpoint() const
{
    return QStringLiteral("%1:%2").arg(m_host).arg(m_port);
}

// 统一封帧并写入 Socket：所有上层业务请求最终都经由此方法发出
bool TcpClient::sendJson(common::MsgType type, const QJsonObject &obj)
{
    if (!isConnected()) {
        return false;
    }

    // 委托 Common 协议层完成 11 字节大端帧头封装 + 紧凑 JSON 序列化
    const QByteArray frame = common::Protocol::encodeJson(type, obj);
    const qint64 written = m_socket->write(frame);
    if (written != frame.size()) {
        emit errorOccurred(QStringLiteral("TCP 发送失败：%1").arg(m_socket->errorString()));
        return false;
    }
    return true;
}

// 发送刷脸打卡/签退/门禁核验请求：校验消息类型白名单，将 JPEG 编码为 Base64 放入 JSON
bool TcpClient::sendFaceVerify(common::MsgType type, const QByteArray &jpegBytes)
{
    if (type != common::MsgType::FaceClockInReq
        && type != common::MsgType::FaceClockOutReq
        && type != common::MsgType::FaceGateVerifyReq) {
        return false;
    }
    if (jpegBytes.isEmpty()) {
        return false;
    }

    QJsonObject obj;
    obj.insert(QStringLiteral("image_b64"), QString::fromLatin1(jpegBytes.toBase64()));
    obj.insert(QStringLiteral("client_id"), m_clientId);
    return sendJson(type, obj);
}

// 发送新员工入职注册申请：打包个人资料与质检通过的人脸照片（Base64）
bool TcpClient::sendApplyRegister(const QString &name,
                                  const QString &idCard,
                                  const QString &phone,
                                  const QString &address,
                                  const QByteArray &jpegBytes)
{
    if (jpegBytes.isEmpty()) {
        return false;
    }

    QJsonObject obj;
    obj.insert(QStringLiteral("name"), name);
    obj.insert(QStringLiteral("id_card"), idCard);
    obj.insert(QStringLiteral("phone"), phone);
    obj.insert(QStringLiteral("address"), address);
    obj.insert(QStringLiteral("image_b64"), QString::fromLatin1(jpegBytes.toBase64()));
    return sendJson(common::MsgType::ApplyRegisterReq, obj);
}

// 发送员工请假申请：字段名与 Server 端审批入库解析约定严格一致
bool TcpClient::sendApplyLeave(const QString &empId,
                               const QString &name,
                               const QString &leaveType,
                               const QString &startDate,
                               const QString &endDate,
                               const QString &reason)
{
    QJsonObject obj;
    obj.insert(QStringLiteral("emp_id"), empId);
    obj.insert(QStringLiteral("name"), name);
    obj.insert(QStringLiteral("leave_type"), leaveType);
    obj.insert(QStringLiteral("start_date"), startDate);
    obj.insert(QStringLiteral("end_date"), endDate);
    obj.insert(QStringLiteral("reason"), reason);
    return sendJson(common::MsgType::ApplyLeaveReq, obj);
}

// 发送员工离职申请
bool TcpClient::sendApplyResign(const QString &empId,
                                const QString &name,
                                const QString &leaveDate,
                                const QString &reason)
{
    QJsonObject obj;
    obj.insert(QStringLiteral("emp_id"), empId);
    obj.insert(QStringLiteral("name"), name);
    obj.insert(QStringLiteral("leave_date"), leaveDate);
    obj.insert(QStringLiteral("reason"), reason);
    return sendJson(common::MsgType::ApplyResignReq, obj);
}

// 发送员工出差备用金申请
bool TcpClient::sendApplyAdvance(const QString &empId,
                                 const QString &name,
                                 const QString &destination,
                                 int days,
                                 double amount,
                                 const QString &reason)
{
    QJsonObject obj;
    obj.insert(QStringLiteral("emp_id"), empId);
    obj.insert(QStringLiteral("name"), name);
    obj.insert(QStringLiteral("destination"), destination);
    obj.insert(QStringLiteral("days"), days);
    obj.insert(QStringLiteral("amount"), amount);
    obj.insert(QStringLiteral("reason"), reason);
    return sendJson(common::MsgType::ApplyAdvanceReq, obj);
}

// 建连成功回调：进入“在线保活态”——停重连、清旧缓存、启心跳，并立即主动发首帧心跳探测链路
void TcpClient::onConnected()
{
    m_reconnectTimer->stop();
    m_recvBuffer.clear();
    m_heartbeatTimer->start();

    emit connectionStateChanged(true, endpoint());
    onHeartbeatTimeout();
}

// 断连回调：进入“离线待重连态”——停心跳、清残包；若非正在销毁则通知 UI 并调度重连
void TcpClient::onDisconnected()
{
    m_heartbeatTimer->stop();
    m_recvBuffer.clear();

    if (!m_shuttingDown) {
        emit connectionStateChanged(false, endpoint());
        scheduleReconnect();
    }
}

// 字节到达回调：流式累积 + while 循环拆包，完整处理 TCP 粘包（一次到达多帧）与半包（单帧分片）
void TcpClient::onReadyRead()
{
    m_recvBuffer.append(m_socket->readAll());

    common::Packet pkt;
    QString err;
    // 只要缓冲区头部能凑齐一整帧就持续取出并路由，直到缓冲区为空或只剩未收全的半包
    while (common::Protocol::tryDecode(m_recvBuffer, pkt, &err)) {
        handlePacket(pkt);
        err.clear();
    }

    // 注意区分“正常等待半包（err 为空）”与“协议头损坏/超限（err 非空）”
    if (!err.isEmpty()) {
        emit errorOccurred(QStringLiteral("TCP 协议解包异常：%1").arg(err));
    }
}

// Socket 错误回调（如服务端未启动导致的 ConnectionRefused、网络中断等）：上报错误并触发重连
void TcpClient::onSocketError(QAbstractSocket::SocketError)
{
    if (m_shuttingDown) {
        return;
    }

    m_heartbeatTimer->stop();
    emit connectionStateChanged(false, endpoint());
    emit errorOccurred(QStringLiteral("网络连接异常（%1）：%2")
                           .arg(endpoint(), m_socket->errorString()));
    scheduleReconnect();
}

// 周期心跳发送：附带当前 UTC 毫秒时间戳，既可保活 NAT/TCP 连接，又能在服务端记录最近活跃时间
void TcpClient::onHeartbeatTimeout()
{
    if (!isConnected()) {
        return;
    }

    QJsonObject obj;
    obj.insert(QStringLiteral("ts"), QDateTime::currentMSecsSinceEpoch());
    sendJson(common::MsgType::Heartbeat, obj);
}

// 延迟重连触发：仅在非关闭、允许重连且 Socket 已彻底回到 UnconnectedState 时才再次发起握手
void TcpClient::onReconnectTimeout()
{
    if (m_shuttingDown || !m_autoReconnect || isConnected()) {
        return;
    }

    if (m_socket->state() == QAbstractSocket::UnconnectedState) {
        m_recvBuffer.clear();
        m_socket->connectToHost(m_host, m_port);
    }
}

// 调度下一次自动重连：通过 isActive() 防止 onSocketError 与 onDisconnected 连续触发时重置倒计时
void TcpClient::scheduleReconnect()
{
    if (!m_shuttingDown && m_autoReconnect && !m_reconnectTimer->isActive()) {
        m_reconnectTimer->start();
    }
}

// 协议包业务分发器：过滤心跳回包，解析 JSON 载荷并转换为强类型业务信号交给 UI 层处理
void TcpClient::handlePacket(const common::Packet &pkt)
{
    // 心跳响应无需惊动 UI 层
    if (pkt.type == common::MsgType::Heartbeat) {
        return;
    }

    QJsonObject obj;
    QString err;
    if (!common::Protocol::parseJson(pkt.payload, obj, &err)) {
        emit errorOccurred(QStringLiteral("JSON 解析失败：%1").arg(err));
        return;
    }

    switch (pkt.type) {
    case common::MsgType::ServerBroadcast:
        // 服务端群发公告：提取正文与时间戳更新客户端顶部滚动栏
        emit broadcastReceived(obj.value(QStringLiteral("content")).toString(),
                               obj.value(QStringLiteral("created_at")).toString());
        break;
    case common::MsgType::FaceVerifyResp:
        // 刷脸打卡/签退/门禁核验结果回包
        emit faceVerifyRespReceived(obj);
        break;
    case common::MsgType::ApplySubmitResp:
        // 入职/请假/离职/备用金申请受理回包
        emit applySubmitRespReceived(obj);
        break;
    default:
        // 忽略客户端未订阅的其他消息类型，保持向前兼容
        break;
    }
}
