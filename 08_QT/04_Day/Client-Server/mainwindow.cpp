#include "mainwindow.h"
#include "ui_mainwindow.h"

MainWindow::MainWindow(QWidget *parent)
    : QMainWindow(parent)
    , ui(new Ui::MainWindow)
{
    ui->setupUi(this);

    client_socket = new QTcpSocket(this);
    connect(ui->btn_connect, &QPushButton::clicked, this, &MainWindow::onConnectClicked);
    connect(ui->btn_send, &QPushButton::clicked, this, &MainWindow::onSendClicked);
    connect(client_socket, &QTcpSocket::connected, this, &MainWindow::onConnected);
    connect(client_socket, &QTcpSocket::readyRead, this, &MainWindow::recvServerMsg);
}

MainWindow::~MainWindow()
{
    client_socket->close();
    delete ui;
}

void MainWindow::onConnectClicked() {
    QString ip = ui->lineEdit_ip->text();
    quint16 port = ui->lineEdit_port->text().toUShort();
    client_socket->connectToHost(QHostAddress(ip), port);
}
void MainWindow::onSendClicked() {
    if (client_socket->state() != QAbstractSocket::ConnectedState) return;
    QString msg = ui->send_textEdit->toPlainText();
    client_socket->write(msg.toUtf8());
}
void MainWindow::onConnected() {

}
void MainWindow::recvServerMsg() {
    QByteArray data = client_socket->readAll();

    ui->recv_textBrowser->append(QString::fromUtf8(data));
}