#include "tcp_server.h"

#include <QAbstractSocket>
#include <QByteArray>
#include <QHostAddress>
#include <QJsonDocument>
#include <QTcpServer>
#include <QTcpSocket>

tcpServer::tcpServer(QObject *parent)
    : QObject(parent)
    , m_server(new QTcpServer(this))
{
    connect(m_server, &QTcpServer::newConnection,
            this, &tcpServer::onNewConnection);
}

tcpServer::~tcpServer()
{
    stopListen();
}

bool tcpServer::startListen(quint16 port)
{
    if (m_server->isListening()) {
        return true;
    }

    if (!m_server->listen(QHostAddress::Any, port)) {
        emit errorOccurred(QString("端口 %1 监听失败: %2")
                               .arg(port)
                               .arg(m_server->errorString()));
        return false;
    }
    return true;
}

void tcpServer::stopListen()
{
    for (QTcpSocket *client : std::as_const(m_clients)) {
        client->disconnect(this);
        client->abort();
        client->deleteLater();
    }
    m_clients.clear();

    if (m_server->isListening()) {
        m_server->close();
    }
}

bool tcpServer::isListening() const
{
    return m_server && m_server->isListening();
}

quint16 tcpServer::serverPort() const
{
    return m_server ? m_server->serverPort() : 0;
}

int tcpServer::clientCount() const
{
    return m_clients.size();
}

bool tcpServer::sendJson(QTcpSocket *client, const QJsonObject &obj)
{
    if (!client || client->state() != QAbstractSocket::ConnectedState) {
        return false;
    }

    QByteArray data = QJsonDocument(obj).toJson(QJsonDocument::Compact);
    data.append('\n');
    return client->write(data) != -1;
}

int tcpServer::broadcastJson(const QJsonObject &obj)
{
    QByteArray data = QJsonDocument(obj).toJson(QJsonDocument::Compact);
    data.append('\n');

    int sentCount = 0;
    for (QTcpSocket *client : std::as_const(m_clients)) {
        if (client && client->state() == QAbstractSocket::ConnectedState) {
            if (client->write(data) != -1) {
                ++sentCount;
            }
        }
    }
    return sentCount;
}

void tcpServer::onNewConnection()
{
    while (m_server->hasPendingConnections()) {
        QTcpSocket *client = m_server->nextPendingConnection();
        m_clients.append(client);

        connect(client, &QTcpSocket::readyRead, this, [this, client]() {
            while (client->canReadLine()) {
                const QByteArray line = client->readLine().trimmed();
                if (line.isEmpty()) {
                    continue;
                }

                QJsonParseError err;
                const QJsonDocument doc = QJsonDocument::fromJson(line, &err);
                if (err.error != QJsonParseError::NoError || !doc.isObject()) {
                    emit errorOccurred(QString("收到非法 JSON: %1").arg(err.errorString()));
                    continue;
                }

                emit messageReceived(client, doc.object());
            }
        });

        connect(client, &QTcpSocket::disconnected, this, [this, client]() {
            m_clients.removeOne(client);
            client->deleteLater();
            emit clientCountChanged(m_clients.size());
        });

        emit clientCountChanged(m_clients.size());
    }
}
