#include "tcp_client.h"

#include <QAbstractSocket>
#include <QByteArray>
#include <QJsonDocument>
#include <QTcpSocket>
#include <QTimer>

tcpClient::tcpClient(QObject *parent)
    : QObject(parent)
    , m_socket(new QTcpSocket(this))
    , m_reconnectTimer(new QTimer(this))
{
    // 连接时间设置
    m_reconnectTimer->setInterval(3000);
    connect(m_reconnectTimer, &QTimer::timeout,
            this, &tcpClient::onReconnectTimeout);

    // 正常连接后关闭重连计时器
    connect(m_socket, &QTcpSocket::connected, this, [this]() {
        m_reconnectTimer->stop();
        emit connected();
    });

    // 关闭TPC连接后打开重连计时器
    connect(m_socket, &QTcpSocket::disconnected, this, [this]() {
        emit disconnected();
        if (m_shouldReconnect && !m_reconnectTimer->isActive()) {
            m_reconnectTimer->start();
        }
    });

    // 错误输出
    connect(m_socket, &QTcpSocket::errorOccurred,
            this, [this](QAbstractSocket::SocketError) {
                emit errorOccurred(m_socket->errorString());
                if (m_shouldReconnect && !isConnected() && !m_reconnectTimer->isActive()) {
                    m_reconnectTimer->start();
                }
            });

    // 读
    connect(m_socket, &QTcpSocket::readyRead,
            this, &tcpClient::onReadyRead);
}

tcpClient::~tcpClient()
{
    // 析构函数结束时关闭所有内容
    //// 暂停计时器, 关闭Tcp连接,
    m_shouldReconnect = false;
    m_reconnectTimer->stop();
    m_socket->disconnect(this);
    m_socket->abort();
}

void tcpClient::connectToServer(const QString &host, quint16 port)
{
    m_host = host;
    m_port = port;
    m_shouldReconnect = true;
    m_reconnectTimer->stop();

    if (m_socket->state() != QAbstractSocket::UnconnectedState) {
        m_socket->abort();
    }
    m_socket->connectToHost(m_host, m_port);
}

void tcpClient::disconnectFromServer()
{
    m_shouldReconnect = false;
    m_reconnectTimer->stop();
    if (m_socket->state() != QAbstractSocket::UnconnectedState) {
        m_socket->disconnectFromHost();
    }
}

bool tcpClient::isConnected() const
{
    return m_socket && m_socket->state() == QAbstractSocket::ConnectedState;
}

bool tcpClient::sendJson(const QJsonObject &obj)
{
    if (!isConnected()) {
        return false;
    }

    QByteArray data = QJsonDocument(obj).toJson(QJsonDocument::Compact);
    data.append('\n'); // 末尾换行符作为一整条消息的结束标记
    return m_socket->write(data) != -1;
}

void tcpClient::onReadyRead()
{
    // 按 '\n' 逐行读取完整 JSON（自动处理拆包和黏包）
    while (m_socket->canReadLine()) {
        const QByteArray line = m_socket->readLine().trimmed();
        if (line.isEmpty()) {
            continue;
        }

        QJsonParseError err;
        const QJsonDocument doc = QJsonDocument::fromJson(line, &err);
        if (err.error != QJsonParseError::NoError || !doc.isObject()) {
            emit errorOccurred(QString("JSON 解析失败: %1").arg(err.errorString()));
            continue;
        }

        emit messageReceived(doc.object());
    }
}

void tcpClient::onReconnectTimeout()
{
    if (!m_shouldReconnect || m_host.isEmpty() || m_port == 0) {
        m_reconnectTimer->stop();
        return;
    }

    if (m_socket->state() == QAbstractSocket::UnconnectedState) {
        m_socket->connectToHost(m_host, m_port);
    }
}
