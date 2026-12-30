#ifndef TCP_SERVER_H
#define TCP_SERVER_H

#include <QJsonObject>
#include <QList>
#include <QObject>
#include <QString>

class QTcpServer;
class QTcpSocket;

class tcpServer : public QObject
{
    Q_OBJECT
public:
    explicit tcpServer(QObject *parent = nullptr);
    ~tcpServer() override;

    bool startListen(quint16 port);
    void stopListen();
    bool isListening() const;
    quint16 serverPort() const;
    int clientCount() const;

    // 单发 / 群发 JSON（末尾自动加 '\n'）
    bool sendJson(QTcpSocket *client, const QJsonObject &obj);
    int broadcastJson(const QJsonObject &obj);

signals:
    void clientCountChanged(int count);
    void messageReceived(QTcpSocket *client, const QJsonObject &msg);
    void errorOccurred(const QString &err);

private slots:
    void onNewConnection();

private:
    QTcpServer *m_server = nullptr;
    QList<QTcpSocket *> m_clients;
};

#endif // TCP_SERVER_H
