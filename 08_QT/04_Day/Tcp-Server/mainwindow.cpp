#include "mainwindow.h"
#include "ui_mainwindow.h"

#include <QTcpServer>
#include <QTcpSocket>

MainWindow::MainWindow(QWidget *parent)
    : QMainWindow(parent)
    , ui(new Ui::MainWindow)
{
    ui->setupUi(this);

    // Create Tcp_Server
    tcp_server = new QTcpServer(this);

    // Listen
    tcp_server->listen(QHostAddress("192.168.171.28"), 8888);
    connect(ui->btn_send, &QPushButton::clicked, this, &MainWindow::onSendbtClicked);
    connect(tcp_server, &QTcpServer::newConnection, this, &MainWindow::newClientLink);

}

MainWindow::~MainWindow()
{
    if (tcp_socket) tcp_socket->close();
    delete ui;
}

void MainWindow::newClientLink() {
    // create new socket
    tcp_socket = tcp_server->nextPendingConnection();
    connect(tcp_socket, &QTcpSocket::readyRead, this, &MainWindow::recvClientMsg);
    // get socket Ip, Port
    ip_connect = tcp_socket->peerAddress().toString();
    port_connect = tcp_socket->peerPort();
    // flush
    QString msg = ip_connect + ":" + QString::number(port_connect);
    ui->client_listWidget->addItem(msg);
}

void MainWindow::onSendbtClicked() {
    // git TextEdit.text()
    if (!tcp_socket) return;
    QString in_msg = ui->send_textEdit->toPlainText();

    tcp_socket->write(in_msg.toUtf8());
}

void MainWindow::recvClientMsg() {
    QByteArray recv_msg = tcp_socket->readAll();

    ui->recv_textBrowser->append(recv_msg);
}

