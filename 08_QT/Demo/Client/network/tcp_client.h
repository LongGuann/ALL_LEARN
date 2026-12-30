#ifndef TCP_CLIENT_H
#define TCP_CLIENT_H

#include <QJsonObject>
#include <QObject>
#include <QString>

class QTcpSocket;
class QTimer;

class tcpClient : public QObject
{
    Q_OBJECT
public:
    explicit tcpClient(QObject *parent = nullptr);
    ~tcpClient() override;

    // 连接 / 断开 / 状态
    void connectToServer(const QString &host, quint16 port);
    void disconnectFromServer();
    bool isConnected() const;

    // 发送一行 JSON（末尾自动加 '\n'，未连接返回 false）
    bool sendJson(const QJsonObject &obj);

signals:
    void connected();
    void disconnected();
    void messageReceived(const QJsonObject &msg);
    void errorOccurred(const QString &err);

private slots:
    void onReadyRead();
    void onReconnectTimeout();

private:
    QTcpSocket *m_socket = nullptr;
    QTimer *m_reconnectTimer = nullptr;
    QString m_host;
    quint16 m_port = 0;
    bool m_shouldReconnect = false;
};

#endif // TCP_CLIENT_H
