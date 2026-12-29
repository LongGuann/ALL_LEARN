/**
 * @file tcp_server.cpp
 * @brief TcpServer 的具体实现：TCP 分包路由、QThreadPool 异步推理与主线程业务落库。
 *
 * 【关键并发与业务机制】
 * 1. QReadWriteLock 特征库缓存：主线程在入职/离职审批后通过 QWriteLocker 替换 m_activeGallery；
 *    收到人脸核验请求时在 QReadLocker 下快速拷贝快照给 QRunnable，工作线程完全不阻塞 UI 刷新；
 * 2. QThreadPool + QMetaObject::invokeMethod 线程编排：
 *    - OpenCV 解码、YuNet 检测、SFace 特征提取与 1:N 余弦匹配全部在工作线程执行；
 *    - 推理完成后通过 `Qt::QueuedConnection` 投递回主线程执行 finalizeFaceVerify()，确保
 *      SQLite 写入、QHash 冷却表更新与 QTcpSocket 写包全部满足主线程亲和性要求；
 * 3. 安全关机屏障：析构时先置位 `m_shuttingDown`，再停服并 `waitForDone()`，防止工作线程
 *    在对象销毁后访问悬空指针；
 * 4. 考勤业务规则：上班 60 秒防连刷冷却（COOLDOWN）、09:00 迟到判定（LATE）、18:00 早退判定
 *    （EARLY_LEAVE），以及推理完成后的在职状态二次校验（防止并发离职窗口期误放行）。
 */

#include "network/tcp_server.h"

#include "db/database_manager.h"

#include <QCoreApplication>
#include <QDebug>
#include <QDir>
#include <QFile>
#include <QJsonDocument>
#include <QJsonObject>
#include <QMetaObject>
#include <QReadLocker>
#include <QRegularExpression>
#include <QRunnable>
#include <QTcpServer>
#include <QTcpSocket>
#include <QThreadPool>
#include <QTime>
#include <QWriteLocker>

namespace {

/**
 * @brief 将三类人脸核验协议枚举映射为响应 JSON 中的 action 字段文本。
 * @param type 请求的协议消息类型。
 * @return "clock_in" / "clock_out" / "gate_verify" / "unknown"。
 */
QString actionNameForMsgType(common::MsgType type)
{
    switch (type) {
    case common::MsgType::FaceClockInReq:
        return QStringLiteral("clock_in");
    case common::MsgType::FaceClockOutReq:
        return QStringLiteral("clock_out");
    case common::MsgType::FaceGateVerifyReq:
        return QStringLiteral("gate_verify");
    default:
        return QStringLiteral("unknown");
    }
}

} // namespace

TcpServer::TcpServer(DatabaseManager *db,
                     FaceEngine *faceEngine,
                     QObject *parent)
    : QObject(parent)
    , m_db(db)
    , m_faceEngine(faceEngine)
    , m_server(new QTcpServer(this))
    , m_threadPool(new QThreadPool(this))
    , m_dataDir(QCoreApplication::applicationDirPath() + QStringLiteral("/data"))
{
    // 使用独立线程池并至少分配 2 个工作线程，避免占用 Qt 全局线程池
    m_threadPool->setMaxThreadCount(qMax(2, QThread::idealThreadCount()));
    connect(m_server, &QTcpServer::newConnection, this, &TcpServer::onNewConnection);
}

TcpServer::~TcpServer()
{
    // 关键关机顺序：
    // 1. 先置位原子关闭标志，阻止在途工作线程再向主线程投递 finalizeFaceVerify；
    // 2. 停止监听并释放所有客户端 Socket；
    // 3. 阻塞等待线程池内正在执行的推理任务全部返回，确保 FaceEngine/TcpServer 不被悬空访问
    m_shuttingDown.store(true);
    stop();
    if (m_threadPool) {
        m_threadPool->waitForDone();
    }
}

bool TcpServer::start(quint16 port, const QHostAddress &address, QString *errorMsg)
{
    if (m_server->isListening()) {
        stop();
    }

    if (!m_server->listen(address, port)) {
        const QString err = m_server->errorString();
        if (errorMsg) {
            *errorMsg = QStringLiteral("TCP 服务监听端口 %1 失败：%2").arg(port).arg(err);
        }
        emit listenStateChanged(false, QString(), 0);
        return false;
    }

    // 将 Any/AnyIPv4 规范展示为直观的 "0.0.0.0:<实际绑定端口>"（支持 port=0 随机端口场景）
    const QString hostStr = (address == QHostAddress::Any || address == QHostAddress::AnyIPv4)
                                ? QStringLiteral("0.0.0.0")
                                : address.toString();
    m_listenEndpoint = QStringLiteral("%1:%2").arg(hostStr).arg(m_server->serverPort());
    emit listenStateChanged(true, m_listenEndpoint, m_buffers.size());
    emit logMessage(QStringLiteral("TCP 服务已启动监听：%1").arg(m_listenEndpoint));
    return true;
}

void TcpServer::stop()
{
    // 先拷贝键集合再遍历关闭：避免在迭代 QHash 的同时修改容器；
    // 并在关闭前断开 socket->this 信号，防止批量停服时重入触发 onSocketDisconnected
    const auto sockets = m_buffers.keys();
    for (QTcpSocket *sock : sockets) {
        if (sock) {
            sock->disconnect(this);
            sock->disconnectFromHost();
            sock->close();
            sock->deleteLater();
        }
    }
    m_buffers.clear();

    if (m_server->isListening()) {
        m_server->close();
    }
    m_listenEndpoint.clear();
    emit listenStateChanged(false, QString(), 0);
}

bool TcpServer::isListening() const
{
    return m_server && m_server->isListening();
}

int TcpServer::onlineClientCount() const
{
    return m_buffers.size();
}

void TcpServer::setDataDir(const QString &dataDir)
{
    if (!dataDir.trimmed().isEmpty()) {
        m_dataDir = dataDir;
    }
}

void TcpServer::setCosineThreshold(double threshold)
{
    m_cosineThreshold.store(threshold);
}

double TcpServer::cosineThreshold() const
{
    return m_cosineThreshold.load();
}

void TcpServer::refreshGallery()
{
    // 1. 先在无锁状态下从 SQLite 读取全量在职员工，缩短写锁占用时间
    QVector<common::EmployeeRecord> activeList;
    if (m_db && m_db->isOpen()) {
        activeList = m_db->loadActiveEmployees();
    }

    // 2. 获取独占写锁，以 O(1) 移动语义原子替换内存特征库缓存
    int count = 0;
    {
        QWriteLocker locker(&m_galleryLock);
        m_activeGallery = std::move(activeList);
        count = m_activeGallery.size();
    }

    emit galleryCountChanged(count);
}

int TcpServer::galleryCount() const
{
    QReadLocker locker(&m_galleryLock);
    return m_activeGallery.size();
}

bool TcpServer::broadcastMessage(const QString &content,
                                 QString *outCreatedAt,
                                 QString *errorMsg)
{
    const QString trimmed = content.trimmed();
    if (trimmed.isEmpty()) {
        if (errorMsg) *errorMsg = QStringLiteral("广播内容不能为空");
        return false;
    }

    // 1. 先落库记录广播历史，若写库失败则中止推送以保证历史与下发一致
    const QString createdAt = QDateTime::currentDateTime().toString(QStringLiteral("yyyy-MM-dd HH:mm:ss"));
    if (m_db && m_db->isOpen()) {
        if (m_db->insertBroadcast(trimmed, createdAt, errorMsg) < 0) {
            return false;
        }
    }

    // 2. 一次性编码二进制协议帧，群发至所有处于 ConnectedState 的在线客户端
    QJsonObject obj;
    obj.insert(QStringLiteral("content"), trimmed);
    obj.insert(QStringLiteral("created_at"), createdAt);
    const QByteArray frame = common::Protocol::encodeJson(common::MsgType::ServerBroadcast, obj);

    for (auto it = m_buffers.begin(); it != m_buffers.end(); ++it) {
        QTcpSocket *sock = it.key();
        if (sock && sock->state() == QAbstractSocket::ConnectedState) {
            sock->write(frame);
            sock->flush();
        }
    }

    if (outCreatedAt) {
        *outCreatedAt = createdAt;
    }
    emit broadcastSent(trimmed, createdAt);
    return true;
}

void TcpServer::onNewConnection()
{
    // 必须用 while 循环消费全部 pending 连接（高并发下多个连接可能合并触发一次 newConnection 信号）
    while (m_server->hasPendingConnections()) {
        QTcpSocket *socket = m_server->nextPendingConnection();
        if (!socket) {
            continue;
        }
        m_buffers.insert(socket, QByteArray());
        connect(socket, &QTcpSocket::readyRead, this, &TcpServer::onSocketReadyRead);
        connect(socket, &QTcpSocket::disconnected, this, &TcpServer::onSocketDisconnected);

        emit listenStateChanged(m_server->isListening(), m_listenEndpoint, m_buffers.size());
    }
}

void TcpServer::onSocketReadyRead()
{
    auto *socket = qobject_cast<QTcpSocket *>(sender());
    if (!socket || !m_buffers.contains(socket)) {
        return;
    }

    // 将内核缓冲区新到达的字节追加至该连接专属的累积缓冲区
    QByteArray &buffer = m_buffers[socket];
    buffer.append(socket->readAll());

    // 循环尝试解码完整协议帧，兼容 TCP 粘包（一次收到多帧）与半包（不足一帧则保留等待下次 readyRead）
    common::Packet packet;
    QString err;
    while (common::Protocol::tryDecode(buffer, packet, &err)) {
        handlePacket(socket, packet);
        // 防御性检查：若业务处理过程中该 Socket 被断开移除，立即中止循环避免悬空引用 buffer
        if (!m_buffers.contains(socket)) {
            return;
        }
        err.clear();
    }

    if (!err.isEmpty()) {
        qWarning() << "[TcpServer] Protocol decode error from"
                   << socket->peerAddress().toString() << ":" << err;
    }
}

void TcpServer::onSocketDisconnected()
{
    auto *socket = qobject_cast<QTcpSocket *>(sender());
    if (!socket) {
        return;
    }

    // 移除接收缓冲并延迟销毁 Socket，同时通知界面刷新在线终端数量
    m_buffers.remove(socket);
    socket->deleteLater();
    emit listenStateChanged(m_server->isListening(), m_listenEndpoint, m_buffers.size());
}

void TcpServer::sendJson(QTcpSocket *socket, common::MsgType type, const QJsonObject &obj)
{
    if (!socket || socket->state() != QAbstractSocket::ConnectedState) {
        return;
    }
    const QByteArray frame = common::Protocol::encodeJson(type, obj);
    socket->write(frame);
    socket->flush();
}

void TcpServer::sendApplySubmitResp(QTcpSocket *socket,
                                    bool ok,
                                    const QString &reqType,
                                    qint64 requestId,
                                    const QString &message)
{
    QJsonObject resp;
    resp.insert(QStringLiteral("ok"), ok);
    resp.insert(QStringLiteral("req_type"), reqType);
    resp.insert(QStringLiteral("request_id"), requestId);
    resp.insert(QStringLiteral("message"), message);
    sendJson(socket, common::MsgType::ApplySubmitResp, resp);
}

void TcpServer::handlePacket(QTcpSocket *socket, const common::Packet &packet)
{
    // 顶层协议路由器：按 MsgType 分发至心跳、人脸核验或四类自助审批处理函数
    switch (packet.type) {
    case common::MsgType::Heartbeat:
        handleHeartbeat(socket, packet.payload);
        break;
    case common::MsgType::FaceClockInReq:
    case common::MsgType::FaceClockOutReq:
    case common::MsgType::FaceGateVerifyReq:
        handleFaceVerifyReq(socket, packet.type, packet.payload);
        break;
    case common::MsgType::ApplyRegisterReq:
        handleApplyRegisterReq(socket, packet.payload);
        break;
    case common::MsgType::ApplyLeaveReq:
        handleApplyLeaveReq(socket, packet.payload);
        break;
    case common::MsgType::ApplyResignReq:
        handleApplyResignReq(socket, packet.payload);
        break;
    case common::MsgType::ApplyAdvanceReq:
        handleApplyAdvanceReq(socket, packet.payload);
        break;
    default:
        qWarning() << "[TcpServer] Unhandled MsgType:" << static_cast<quint16>(packet.type);
        break;
    }
}

void TcpServer::handleHeartbeat(QTcpSocket *socket, const QByteArray &payload)
{
    Q_UNUSED(payload);
    QJsonObject resp;
    resp.insert(QStringLiteral("ts"), QDateTime::currentMSecsSinceEpoch());
    sendJson(socket, common::MsgType::Heartbeat, resp);
}

void TcpServer::handleFaceVerifyReq(QTcpSocket *socket,
                                    common::MsgType msgType,
                                    const QByteArray &payload)
{
    // 1. 在主线程完成轻量级 JSON 解析与 Base64 图像解码，无效请求直接快速失败回包
    QJsonObject reqObj;
    QString parseErr;
    if (!common::Protocol::parseJson(payload, reqObj, &parseErr)) {
        QJsonObject resp;
        resp.insert(QStringLiteral("ok"), false);
        resp.insert(QStringLiteral("action"), actionNameForMsgType(msgType));
        resp.insert(QStringLiteral("emp_id"), QString());
        resp.insert(QStringLiteral("name"), QString());
        resp.insert(QStringLiteral("similarity"), 0.0);
        resp.insert(QStringLiteral("threshold"), m_cosineThreshold.load());
        resp.insert(QStringLiteral("status"), QStringLiteral("DENIED"));
        resp.insert(QStringLiteral("message"), QStringLiteral("请求 JSON 解析失败：%1").arg(parseErr));
        resp.insert(QStringLiteral("server_time"), QTime::currentTime().toString(QStringLiteral("HH:mm:ss")));
        sendJson(socket, common::MsgType::FaceVerifyResp, resp);
        return;
    }

    const QString imageB64 = reqObj.value(QStringLiteral("image_b64")).toString();
    const QByteArray imageBytes = QByteArray::fromBase64(imageB64.toLatin1());
    const double threshold = m_cosineThreshold.load();

    if (imageBytes.isEmpty()) {
        QJsonObject resp;
        resp.insert(QStringLiteral("ok"), false);
        resp.insert(QStringLiteral("action"), actionNameForMsgType(msgType));
        resp.insert(QStringLiteral("emp_id"), QString());
        resp.insert(QStringLiteral("name"), QString());
        resp.insert(QStringLiteral("similarity"), 0.0);
        resp.insert(QStringLiteral("threshold"), threshold);
        resp.insert(QStringLiteral("status"), QStringLiteral("DENIED"));
        resp.insert(QStringLiteral("message"), QStringLiteral("未提供有效的人脸图像数据"));
        resp.insert(QStringLiteral("server_time"), QTime::currentTime().toString(QStringLiteral("HH:mm:ss")));
        sendJson(socket, common::MsgType::FaceVerifyResp, resp);
        return;
    }

    // 2. 在共享读锁下拷贝在职特征库快照（QVector 隐式共享写时复制，拷贝极快且与后续刷写完全隔离）
    QVector<common::EmployeeRecord> gallerySnapshot;
    {
        QReadLocker locker(&m_galleryLock);
        gallerySnapshot = m_activeGallery;
    }

    // 用 QPointer 弱引用包裹 socket：若推理期间客户端断开销毁，QPointer 会自动置空，避免野指针写包
    QPointer<QTcpSocket> sockPtr(socket);
    FaceEngine *engine = m_faceEngine;

    // 3. 将 CPU 密集型人脸特征提取 + 1:N 余弦匹配投递到线程池异步执行，不卡顿服务端界面
    m_threadPool->start(QRunnable::create(
        [this, sockPtr, msgType, imageBytes, gallerySnapshot, threshold, engine]() {
            QByteArray probeFeat;
            QString extractErr;
            bool extractOk = false;
            FaceEngine::MatchResult matchRes;

            if (engine && engine->isReady()) {
                extractOk = engine->extractSingleFaceFeature(imageBytes, probeFeat, &extractErr);
                if (extractOk) {
                    matchRes = engine->matchBest1ToN(probeFeat, gallerySnapshot, threshold);
                }
            } else {
                extractErr = QStringLiteral("服务端人脸模型未加载就绪");
            }

            // 关机过程中直接放弃回投
            if (m_shuttingDown.load()) {
                return;
            }

            // 4. 通过 QueuedConnection 切回 TcpServer 所属主线程执行数据库写入与 Socket 响应
            QMetaObject::invokeMethod(
                this,
                [this, sockPtr, msgType, extractOk, extractErr, matchRes, threshold]() {
                    if (m_shuttingDown.load()) {
                        return;
                    }
                    finalizeFaceVerify(sockPtr, msgType, extractOk, extractErr, matchRes, threshold);
                },
                Qt::QueuedConnection);
        }));
}

void TcpServer::finalizeFaceVerify(const QPointer<QTcpSocket> &sockPtr,
                                   common::MsgType msgType,
                                   bool extractOk,
                                   const QString &extractErr,
                                   const FaceEngine::MatchResult &matchRes,
                                   double threshold)
{
    // 本函数始终运行在主线程，可安全访问 m_db、m_lastClockInTime 以及 QTcpSocket
    const QDateTime now = QDateTime::currentDateTime();
    const QString dateStr = now.date().toString(QStringLiteral("yyyy-MM-dd"));
    const QString timeStr = now.time().toString(QStringLiteral("HH:mm:ss"));
    const QString action = actionNameForMsgType(msgType);

    QJsonObject resp;
    resp.insert(QStringLiteral("action"), action);
    resp.insert(QStringLiteral("threshold"), threshold);
    resp.insert(QStringLiteral("server_time"), timeStr);

    if (!extractOk) {
        // 阶段一失败：图像解码/人脸检测/单人校验/特征提取出错
        resp.insert(QStringLiteral("ok"), false);
        resp.insert(QStringLiteral("emp_id"), QString());
        resp.insert(QStringLiteral("name"), QString());
        resp.insert(QStringLiteral("similarity"), 0.0);
        resp.insert(QStringLiteral("status"), QStringLiteral("DENIED"));
        resp.insert(QStringLiteral("message"), extractErr);
    } else if (!matchRes.matched) {
        // 阶段二失败：1:N 最高余弦相似度未达到设定阈值
        resp.insert(QStringLiteral("ok"), false);
        resp.insert(QStringLiteral("emp_id"), QString());
        resp.insert(QStringLiteral("name"), QString());
        resp.insert(QStringLiteral("similarity"), matchRes.score);
        resp.insert(QStringLiteral("status"), QStringLiteral("DENIED"));
        resp.insert(QStringLiteral("message"), QStringLiteral("未注册或门禁已停用，识别未通过"));
    } else if (!m_db || !m_db->existsEmployee(matchRes.empId, true)) {
        // 二次确认在职状态，防止推理期间刚完成离职审批（消除快照到落库间的竞态窗口）
        resp.insert(QStringLiteral("ok"), false);
        resp.insert(QStringLiteral("emp_id"), matchRes.empId);
        resp.insert(QStringLiteral("name"), matchRes.name);
        resp.insert(QStringLiteral("similarity"), matchRes.score);
        resp.insert(QStringLiteral("status"), QStringLiteral("DENIED"));
        resp.insert(QStringLiteral("message"), QStringLiteral("该员工已离职，门禁与考勤权限已停用"));
    } else {
        // 身份核验通过，根据业务模式分别处理门禁/上班/下班逻辑
        resp.insert(QStringLiteral("emp_id"), matchRes.empId);
        resp.insert(QStringLiteral("name"), matchRes.name);
        resp.insert(QStringLiteral("similarity"), matchRes.score);

        if (msgType == common::MsgType::FaceGateVerifyReq) {
            // 门禁核验模式：仅放行，不写入每日考勤记录
            resp.insert(QStringLiteral("ok"), true);
            resp.insert(QStringLiteral("status"), QStringLiteral("GRANTED"));
            resp.insert(QStringLiteral("message"), QStringLiteral("门禁核验通过，请通行"));
        } else if (msgType == common::MsgType::FaceClockInReq) {
            // 上班打卡模式：先检查 60 秒防连刷冷却（COOLDOWN），避免摄像头连续抓拍重复触发
            const auto lastIt = m_lastClockInTime.constFind(matchRes.empId);
            if (lastIt != m_lastClockInTime.constEnd() &&
                lastIt->secsTo(now) < common::kCooldownSeconds) {
                const qint64 remain = common::kCooldownSeconds - lastIt->secsTo(now);
                resp.insert(QStringLiteral("ok"), true);
                resp.insert(QStringLiteral("status"), QStringLiteral("COOLDOWN"));
                resp.insert(QStringLiteral("message"),
                            QStringLiteral("您刚刚已打过上班卡，请 %1 秒后再试").arg(qMax<qint64>(1, remain)));
            } else {
                // 迟到规则：超过设定上班时间（默认 09:00:00）判为 LATE，否则 NORMAL
                const QTime workStart(common::kWorkStartHour, common::kWorkStartMinute, 0);
                const bool isLate = now.time() > workStart;
                const QString status = isLate ? QStringLiteral("LATE") : QStringLiteral("NORMAL");
                QString dbErr;
                if (m_db->recordClockIn(matchRes.empId, dateStr, timeStr, status, matchRes.score, &dbErr)) {
                    m_lastClockInTime.insert(matchRes.empId, now);
                    resp.insert(QStringLiteral("ok"), true);
                    resp.insert(QStringLiteral("status"), status);
                    resp.insert(QStringLiteral("message"),
                                isLate ? QStringLiteral("上班打卡成功（已迟到）")
                                       : QStringLiteral("上班打卡成功"));
                    emit attendanceUpdated(now.date());
                } else {
                    resp.insert(QStringLiteral("ok"), false);
                    resp.insert(QStringLiteral("status"), QStringLiteral("DENIED"));
                    resp.insert(QStringLiteral("message"), QStringLiteral("考勤写入失败：%1").arg(dbErr));
                }
            }
        } else if (msgType == common::MsgType::FaceClockOutReq) {
            // 下班打卡模式：早于设定下班时间（默认 18:00:00）判为 EARLY_LEAVE，否则 NORMAL
            const QTime workEnd(common::kWorkEndHour, common::kWorkEndMinute, 0);
            const bool isEarly = now.time() < workEnd;
            const QString status = isEarly ? QStringLiteral("EARLY_LEAVE") : QStringLiteral("NORMAL");
            QString dbErr;
            if (m_db->recordClockOut(matchRes.empId, dateStr, timeStr, status, matchRes.score, &dbErr)) {
                resp.insert(QStringLiteral("ok"), true);
                resp.insert(QStringLiteral("status"), status);
                resp.insert(QStringLiteral("message"),
                            isEarly ? QStringLiteral("下班打卡成功（早退）")
                                    : QStringLiteral("下班打卡成功"));
                emit attendanceUpdated(now.date());
            } else {
                resp.insert(QStringLiteral("ok"), false);
                resp.insert(QStringLiteral("status"), QStringLiteral("DENIED"));
                resp.insert(QStringLiteral("message"), QStringLiteral("考勤写入失败：%1").arg(dbErr));
            }
        }
    }

    // 仅当客户端连接仍然存活时才发送响应帧
    if (sockPtr) {
        sendJson(sockPtr.data(), common::MsgType::FaceVerifyResp, resp);
    }
}

void TcpServer::handleApplyRegisterReq(QTcpSocket *socket, const QByteArray &payload)
{
    const QString reqType = QStringLiteral("REGISTER");
    QJsonObject obj;
    QString err;
    if (!common::Protocol::parseJson(payload, obj, &err)) {
        sendApplySubmitResp(socket, false, reqType, 0, QStringLiteral("申请数据解析失败：%1").arg(err));
        return;
    }

    // 1. 提取表单字段与 Base64 编码的入职抓拍照
    const QString name = obj.value(QStringLiteral("name")).toString().trimmed();
    const QString idCard = obj.value(QStringLiteral("id_card")).toString().trimmed();
    const QString phone = obj.value(QStringLiteral("phone")).toString().trimmed();
    const QString address = obj.value(QStringLiteral("address")).toString().trimmed();
    const QString imageB64 = obj.value(QStringLiteral("image_b64")).toString();
    const QByteArray imageBytes = QByteArray::fromBase64(imageB64.toLatin1());

    // 2. 服务端兜底正则与业务校验（绝不完全信任客户端前端校验）
    static const QRegularExpression idCardRe(QStringLiteral("^\\d{17}[\\dXx]$"));
    static const QRegularExpression phoneRe(QStringLiteral("^1\\d{10}$"));

    if (name.size() < 2 || name.size() > 20) {
        sendApplySubmitResp(socket, false, reqType, 0, QStringLiteral("姓名长度须为 2~20 个字符"));
        return;
    }
    if (!idCardRe.match(idCard).hasMatch()) {
        sendApplySubmitResp(socket, false, reqType, 0, QStringLiteral("身份证号格式错误（须为 18 位）"));
        return;
    }
    if (!phoneRe.match(phone).hasMatch()) {
        sendApplySubmitResp(socket, false, reqType, 0, QStringLiteral("联系电话格式错误（须为 11 位手机号）"));
        return;
    }
    if (address.isEmpty()) {
        sendApplySubmitResp(socket, false, reqType, 0, QStringLiteral("家庭住址不能为空"));
        return;
    }
    if (imageBytes.isEmpty()) {
        sendApplySubmitResp(socket, false, reqType, 0, QStringLiteral("缺少有效的人脸照片数据"));
        return;
    }
    if (!m_db || !m_db->isOpen()) {
        sendApplySubmitResp(socket, false, reqType, 0, QStringLiteral("服务端数据库未就绪"));
        return;
    }
    if (m_db->existsIdCard(idCard)) {
        sendApplySubmitResp(socket, false, reqType, 0, QStringLiteral("该身份证号已完成注册，请勿重复申请"));
        return;
    }

    // 3. 将人脸照片落盘到 data/faces/ 目录（数据库仅保存路径与轻量 JSON，避免 SQLite 膨胀）
    const QString facesDirPath = m_dataDir + QStringLiteral("/faces");
    QDir facesDir(facesDirPath);
    if (!facesDir.exists() && !facesDir.mkpath(QStringLiteral("."))) {
        sendApplySubmitResp(socket, false, reqType, 0, QStringLiteral("服务端创建人脸存储目录失败"));
        return;
    }

    ++m_faceFileSeq;
    const QString fileName = QStringLiteral("reg_%1_%2.jpg")
                                 .arg(QDateTime::currentMSecsSinceEpoch())
                                 .arg(m_faceFileSeq);
    const QString savedPath = facesDir.filePath(fileName);

    QFile imgFile(savedPath);
    if (!imgFile.open(QIODevice::WriteOnly)) {
        sendApplySubmitResp(socket, false, reqType, 0, QStringLiteral("服务端保存人脸照片失败"));
        return;
    }
    imgFile.write(imageBytes);
    imgFile.close();

    // 4. 构造剔除了 image_b64 的干净 payload_json，写入 approval_requests 表等待管理员审核
    QJsonObject cleanPayload;
    cleanPayload.insert(QStringLiteral("name"), name);
    cleanPayload.insert(QStringLiteral("id_card"), idCard);
    cleanPayload.insert(QStringLiteral("phone"), phone);
    cleanPayload.insert(QStringLiteral("address"), address);

    common::ApprovalRequest req;
    req.reqType = reqType;
    req.applicantName = name;
    req.payloadJson = QString::fromUtf8(QJsonDocument(cleanPayload).toJson(QJsonDocument::Compact));
    req.faceImgPath = savedPath;
    req.reviewStatus = QStringLiteral("PENDING");

    QString dbErr;
    const qint64 reqId = m_db->insertApprovalRequest(req, &dbErr);
    if (reqId < 0) {
        sendApplySubmitResp(socket, false, reqType, 0, QStringLiteral("保存入职申请失败：%1").arg(dbErr));
        return;
    }

    sendApplySubmitResp(socket, true, reqType, reqId,
                        QStringLiteral("入职注册申请已受理（单号 #%1），请等待管理员审批").arg(reqId));
    emit approvalRequestsUpdated();
}

void TcpServer::handleApplyLeaveReq(QTcpSocket *socket, const QByteArray &payload)
{
    const QString reqType = QStringLiteral("LEAVE");
    QJsonObject obj;
    QString err;
    if (!common::Protocol::parseJson(payload, obj, &err)) {
        sendApplySubmitResp(socket, false, reqType, 0, QStringLiteral("申请数据解析失败：%1").arg(err));
        return;
    }

    const QString empId = obj.value(QStringLiteral("emp_id")).toString().trimmed();
    const QString name = obj.value(QStringLiteral("name")).toString().trimmed();
    const QString leaveType = obj.value(QStringLiteral("leave_type")).toString().trimmed();
    const QString startStr = obj.value(QStringLiteral("start_date")).toString().trimmed();
    const QString endStr = obj.value(QStringLiteral("end_date")).toString().trimmed();
    const QString reason = obj.value(QStringLiteral("reason")).toString().trimmed();

    const QDate startDate = QDate::fromString(startStr, QStringLiteral("yyyy-MM-dd"));
    const QDate endDate = QDate::fromString(endStr, QStringLiteral("yyyy-MM-dd"));

    // 校验必填项、起止日期合法性以及申请人的在职身份
    if (empId.isEmpty() || name.isEmpty() || leaveType.isEmpty() || reason.isEmpty()) {
        sendApplySubmitResp(socket, false, reqType, 0, QStringLiteral("请完整填写工号、姓名、请假类型与事由"));
        return;
    }
    if (!startDate.isValid() || !endDate.isValid() || endDate < startDate) {
        sendApplySubmitResp(socket, false, reqType, 0, QStringLiteral("请假起止日期不合法（结束日期须不早于开始日期）"));
        return;
    }
    if (!m_db || !m_db->isOpen()) {
        sendApplySubmitResp(socket, false, reqType, 0, QStringLiteral("服务端数据库未就绪"));
        return;
    }
    if (!m_db->existsEmployee(empId, true)) {
        sendApplySubmitResp(socket, false, reqType, 0, QStringLiteral("工号 %1 不存在或已离职，无法提交请假申请").arg(empId));
        return;
    }

    common::ApprovalRequest req;
    req.reqType = reqType;
    req.empId = empId;
    req.applicantName = name;
    req.payloadJson = QString::fromUtf8(QJsonDocument(obj).toJson(QJsonDocument::Compact));
    req.reviewStatus = QStringLiteral("PENDING");

    QString dbErr;
    const qint64 reqId = m_db->insertApprovalRequest(req, &dbErr);
    if (reqId < 0) {
        sendApplySubmitResp(socket, false, reqType, 0, QStringLiteral("保存请假申请失败：%1").arg(dbErr));
        return;
    }

    sendApplySubmitResp(socket, true, reqType, reqId,
                        QStringLiteral("请假申请已受理（单号 #%1），等待管理员审批").arg(reqId));
    emit approvalRequestsUpdated();
}

void TcpServer::handleApplyResignReq(QTcpSocket *socket, const QByteArray &payload)
{
    const QString reqType = QStringLiteral("RESIGN");
    QJsonObject obj;
    QString err;
    if (!common::Protocol::parseJson(payload, obj, &err)) {
        sendApplySubmitResp(socket, false, reqType, 0, QStringLiteral("申请数据解析失败：%1").arg(err));
        return;
    }

    const QString empId = obj.value(QStringLiteral("emp_id")).toString().trimmed();
    const QString name = obj.value(QStringLiteral("name")).toString().trimmed();
    const QString leaveDateStr = obj.value(QStringLiteral("leave_date")).toString().trimmed();
    const QString reason = obj.value(QStringLiteral("reason")).toString().trimmed();
    const QDate leaveDate = QDate::fromString(leaveDateStr, QStringLiteral("yyyy-MM-dd"));

    // 校验必填字段、有效预计离职日以及员工当前仍为在职状态
    if (empId.isEmpty() || name.isEmpty() || reason.isEmpty() || !leaveDate.isValid()) {
        sendApplySubmitResp(socket, false, reqType, 0, QStringLiteral("请完整填写工号、姓名、有效预计离职日与说明"));
        return;
    }
    if (!m_db || !m_db->isOpen()) {
        sendApplySubmitResp(socket, false, reqType, 0, QStringLiteral("服务端数据库未就绪"));
        return;
    }
    if (!m_db->existsEmployee(empId, true)) {
        sendApplySubmitResp(socket, false, reqType, 0, QStringLiteral("工号 %1 不存在或已离职，无法提交离职申请").arg(empId));
        return;
    }

    common::ApprovalRequest req;
    req.reqType = reqType;
    req.empId = empId;
    req.applicantName = name;
    req.payloadJson = QString::fromUtf8(QJsonDocument(obj).toJson(QJsonDocument::Compact));
    req.reviewStatus = QStringLiteral("PENDING");

    QString dbErr;
    const qint64 reqId = m_db->insertApprovalRequest(req, &dbErr);
    if (reqId < 0) {
        sendApplySubmitResp(socket, false, reqType, 0, QStringLiteral("保存离职申请失败：%1").arg(dbErr));
        return;
    }

    sendApplySubmitResp(socket, true, reqType, reqId,
                        QStringLiteral("离职申请已受理（单号 #%1），等待管理员审批").arg(reqId));
    emit approvalRequestsUpdated();
}

void TcpServer::handleApplyAdvanceReq(QTcpSocket *socket, const QByteArray &payload)
{
    const QString reqType = QStringLiteral("ADVANCE");
    QJsonObject obj;
    QString err;
    if (!common::Protocol::parseJson(payload, obj, &err)) {
        sendApplySubmitResp(socket, false, reqType, 0, QStringLiteral("申请数据解析失败：%1").arg(err));
        return;
    }

    const QString empId = obj.value(QStringLiteral("emp_id")).toString().trimmed();
    const QString name = obj.value(QStringLiteral("name")).toString().trimmed();
    const QString destination = obj.value(QStringLiteral("destination")).toString().trimmed();
    const int days = obj.value(QStringLiteral("days")).toInt(0);
    const double amount = obj.value(QStringLiteral("amount")).toDouble(0.0);
    const QString reason = obj.value(QStringLiteral("reason")).toString().trimmed();

    // 校验必填字段、出差天数与金额正数约束以及申请人在职状态
    if (empId.isEmpty() || name.isEmpty() || destination.isEmpty() || reason.isEmpty()) {
        sendApplySubmitResp(socket, false, reqType, 0, QStringLiteral("请完整填写工号、姓名、目的地与用途说明"));
        return;
    }
    if (days < 1 || amount <= 0.0) {
        sendApplySubmitResp(socket, false, reqType, 0, QStringLiteral("出差天数须 ≥ 1 且申请金额须 > 0"));
        return;
    }
    if (!m_db || !m_db->isOpen()) {
        sendApplySubmitResp(socket, false, reqType, 0, QStringLiteral("服务端数据库未就绪"));
        return;
    }
    if (!m_db->existsEmployee(empId, true)) {
        sendApplySubmitResp(socket, false, reqType, 0, QStringLiteral("工号 %1 不存在或已离职，无法提交备用金申请").arg(empId));
        return;
    }

    common::ApprovalRequest req;
    req.reqType = reqType;
    req.empId = empId;
    req.applicantName = name;
    req.payloadJson = QString::fromUtf8(QJsonDocument(obj).toJson(QJsonDocument::Compact));
    req.reviewStatus = QStringLiteral("PENDING");

    QString dbErr;
    const qint64 reqId = m_db->insertApprovalRequest(req, &dbErr);
    if (reqId < 0) {
        sendApplySubmitResp(socket, false, reqType, 0, QStringLiteral("保存备用金申请失败：%1").arg(dbErr));
        return;
    }

    sendApplySubmitResp(socket, true, reqType, reqId,
                        QStringLiteral("出差备用金申请已受理（单号 #%1），等待管理员审批").arg(reqId));
    emit approvalRequestsUpdated();
}
