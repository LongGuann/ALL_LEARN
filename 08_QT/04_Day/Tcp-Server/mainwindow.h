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
    void newClientLink();
    void onSendbtClicked();
    void recvClientMsg();

private:
    Ui::MainWindow *ui;

    QTcpServer *tcp_server = nullptr;
    QTcpSocket *tcp_socket = nullptr;
    QString ip_connect;
    quint16 port_connect;
};
#endif // MAINWINDOW_H
