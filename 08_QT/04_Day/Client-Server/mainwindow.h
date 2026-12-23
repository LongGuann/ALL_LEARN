#ifndef MAINWINDOW_H
#define MAINWINDOW_H

#include <QMainWindow>
#include <QTcpServer>
#include <QTcpSocket>

QT_BEGIN_NAMESPACE
namespace Ui {
class MainWindow;
}
QT_END_NAMESPACE

class MainWindow : public QMainWindow
{
    Q_OBJECT

public:
    explicit MainWindow(QWidget *parent = nullptr);
    ~MainWindow() override;

private slots:
    void onConnectClicked(); // 点击连接
    void onSendClicked();    // 点击发送
    void onConnected();      // 连接成功回调
    void recvServerMsg();    // 受到服务器端消息回调

private:
    Ui::MainWindow *ui;

    // QTcpServer *client_server = nullptr;
    QTcpSocket *client_socket = nullptr;

    QString ip_connect;
    quint16 port_connect;
};
#endif // MAINWINDOW_H
