#include "mainwindow.h"
#include "ui_mainwindow.h"

#include <QDebug>
#include <QMessageBox>
#include <QByteArray>


MainWindow::MainWindow(QWidget *parent)
    : QMainWindow(parent)
    , ui(new Ui::MainWindow)
{
    ui->setupUi(this);

    connect(ui->btn_linkPort, &QPushButton::clicked, this, &MainWindow::onLinkbtClicked);
    connect(ui->btn_sendData, &QPushButton::clicked, this, &MainWindow::onSendbtClicked);

    // Test Port
    ui->comboBox_port->addItem("/tmp/vtty0");
    ui->comboBox_port->addItem("/tmp/vtty1");
    // give Serial Port
    QList<QSerialPortInfo> portlist=QSerialPortInfo::availablePorts();
    // Print and display ALl Serial Port
    for(int i=0; i<portlist.size(); i++){
        qDebug()<<"The Port: "<<portlist.at(i).portName();
        // Display Port Name with comboBox_port
        ui->comboBox_port->addItem(portlist.at(i).portName());
    }

    // Baud
    ui->comboBox_baud->addItem("9600", QSerialPort::Baud9600);
    ui->comboBox_baud->addItem("115200", QSerialPort::Baud115200);
    ui->comboBox_baud->setCurrentText("9600");

    // Data
    ui->comboBox_data->addItem("5", QSerialPort::Data5);
    ui->comboBox_data->addItem("6", QSerialPort::Data6);
    ui->comboBox_data->addItem("7", QSerialPort::Data7);
    ui->comboBox_data->addItem("8", QSerialPort::Data8);
    ui->comboBox_data->setCurrentText("8");

    // Stop
    ui->comboBox_stop->addItem("1", QSerialPort::OneStop);
    ui->comboBox_stop->addItem("1.5", QSerialPort::OneAndHalfStop);
    ui->comboBox_stop->addItem("2", QSerialPort::TwoStop);

    // Pard
    ui->comboBox_pard->addItem("无校验", QSerialPort::NoParity);
    ui->comboBox_pard->addItem("奇校验", QSerialPort::OddParity);
    ui->comboBox_pard->addItem("偶校验", QSerialPort::EvenParity);

    // SerialPort Info
    serial_port = new QSerialPort(this);

    // ReadyRead and Recv
    // connect(serial_port, SIGNAL(readyRead()), this, SLOT(recvSerialMsg()));
    connect(serial_port, &QSerialPort::readyRead, this, &MainWindow::recvSerialMsg);
}

MainWindow::~MainWindow()
{
    delete ui;
}

// #include <QMessageBox> 自带的消息盒子函数声明
// static QMessageBox::StandardButton warning(
//     QWidget *parent,
//     const QString &title,
//     const QString &text,
//     QMessageBox::StandardButtons buttons = QMessageBox::Ok
//     );

void MainWindow::onLinkbtClicked() {

    // 如果已经打开，则再次点击时关闭串口
    if (serial_port->isOpen()) {
        // 需要判断用户点“是”还是“否” -> question + 判断返回值
        auto ret = QMessageBox::question(this, "确认", "确定要断开当前串口吗？",
                                         QMessageBox::Yes | QMessageBox::No);
        if (ret == QMessageBox::Yes) {
            serial_port->close();
            ui->btn_linkPort->setText("打开串口");
            setPortConfigEnable(true);
            qDebug() << "串口已关闭";
            return;
        } else {
            return;
        }
    }

    if (ui->comboBox_port->currentText().isEmpty()) {
        qDebug() << "没有可用串口";
        QMessageBox::warning(this, "Warning", "No Using Serial Port!");
        return;
    }

    // Setting Serial Communication
    // Setting PortName
    serial_port->setPortName(ui->comboBox_port->currentText());
    // Setting BaudRate
    serial_port->setBaudRate(ui->comboBox_baud->currentData().value<QSerialPort::BaudRate>());
    // Setting DataBits
    serial_port->setDataBits(ui->comboBox_data->currentData().value<QSerialPort::DataBits>());
    // Setting StopBits
    serial_port->setStopBits(ui->comboBox_stop->currentData().value<QSerialPort::StopBits>());
    // Setting Parity
    serial_port->setParity(ui->comboBox_pard->currentData().value<QSerialPort::Parity>());
    //打开串口
    if(!serial_port->open(QIODevice::ReadWrite)) {
        qDebug() << "The Serial_port Open Failed!";
        QMessageBox::critical(this, "Open Failed!", "Open Serial Port Failed\n" + serial_port->errorString());
        return;
    }

    setPortConfigEnable(false);
    ui->btn_linkPort->setText("断开串口");
    qDebug() << "The Serial_port Open Success";

}

void MainWindow::onSendbtClicked() {
    // git TextEdit.text()
    QString in_msg = ui->send_textEdit->toPlainText();

    // Serial Send
    if(serial_port->isOpen()) {
        if (in_msg.isEmpty()) return;
        if (ui->checkBox_send_hex->isChecked()) {
            serial_port->write(QByteArray::fromHex(in_msg.toUtf8()));
        } else
            serial_port->write(in_msg.toUtf8());
    }
    else {
        QMessageBox::warning(this, "Warning", "Serial Port is Closed Now!!");
        return;
    }
}

void MainWindow::recvSerialMsg() {

    // Read Serial Send Data
    QByteArray recv_msg = serial_port->readAll();

    if (ui->checkBox_recv_hex->isChecked()) {
        recv_msg = recv_msg.toHex(' ').toUpper();
    }
    // 更规范的做法 --> 显式转换字符串
    // QByteArray recv_msg = QString::fromUtf8(recv_msg)

    // Display recv Data to textBrowser
    ui->recv_textBrowser->append(recv_msg);
}

void MainWindow::setPortConfigEnable(bool enable) {
    // False Disable QComboBox Parameter -- 禁用相关参数
    // True  Start QComboBox Parameter   -- 启用相关参数
    ui->comboBox_port->setEnabled(enable);
    ui->comboBox_baud->setEnabled(enable);
    ui->comboBox_data->setEnabled(enable);
    ui->comboBox_stop->setEnabled(enable);
    ui->comboBox_pard->setEnabled(enable);
}

