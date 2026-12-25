#include "mainwindow.h"
#include "ui_mainwindow.h"

#include <QTableWidgetItem>
#include <QPushButton>
#include <QLineEdit>
#include <QTextBrowser>
#include <QComboBox>

#include <QSerialPortInfo>
#include <QSerialPort>

#include <QByteArray>

#include <QModbusRtuSerialClient>
#include <QModbusDataUnit>
#include <QModbusReply>

#include <QDebug>


MainWindow::MainWindow(QWidget *parent)
    : QMainWindow(parent)
    , ui(new Ui::MainWindow)
{
    ui->setupUi(this);

    QStringList m_list;
    m_list.append("地址");
    m_list.append("十六进制");
    m_list.append("十进制");
    m_list.append("数据区");
    ui->tableWidget->setHorizontalHeaderLabels(m_list);

    rtu_serial_client = new QModbusRtuSerialClient(this);



    // Serial ComBoBox
    // give Serial Port
    QList<QSerialPortInfo> portlist = QSerialPortInfo::availablePorts();
    // Print and display ALl Serial Port
    for(int i = 0; i < portlist.size(); i++){
        qDebug() << "The Port: " << portlist.at(i).portName();
        // Display Port Name with comboBox_port
        ui->comboBox_serial->addItem(portlist.at(i).portName());
    }

    // Baud
    ui->comboBox_baud->addItem("9600", QSerialPort::Baud9600);
    ui->comboBox_baud->addItem("115200", QSerialPort::Baud115200);
    ui->comboBox_baud->setCurrentText("9600");

    // Stop
    ui->comboBox_stop->addItem("1", QSerialPort::OneStop);
    ui->comboBox_stop->addItem("1.5", QSerialPort::OneAndHalfStop);
    ui->comboBox_stop->addItem("2", QSerialPort::TwoStop);
    ui->comboBox_stop->setCurrentText("1");

    // data
    ui->comboBox_data->addItem("5", QSerialPort::Data5);
    ui->comboBox_data->addItem("6", QSerialPort::Data6);
    ui->comboBox_data->addItem("7", QSerialPort::Data7);
    ui->comboBox_data->addItem("8", QSerialPort::Data8);
    ui->comboBox_data->setCurrentText("8");

    // Parity
    ui->comboBox_parity->addItem("无校验", QSerialPort::NoParity);
    ui->comboBox_parity->addItem("奇校验", QSerialPort::OddParity);
    ui->comboBox_parity->addItem("偶校验", QSerialPort::EvenParity);

    // Data Type (数据区类型)

    ui->comboBox_data_type->addItem("线圈 (0x)",       QModbusDataUnit::Coils);
    ui->comboBox_data_type->addItem("离散输入 (1x)",   QModbusDataUnit::DiscreteInputs);
    ui->comboBox_data_type->addItem("输入寄存器 (3x)", QModbusDataUnit::InputRegisters);
    ui->comboBox_data_type->addItem("保持寄存器 (4x)", QModbusDataUnit::HoldingRegisters);


    connect(ui->btn_open_serial, &QPushButton::clicked, this ,[this]() {
        // Setting Serial Communication
        rtu_serial_client->setTimeout(ui->lineEdit_time->text().toInt());

        rtu_serial_client->setNumberOfRetries(ui->lineEdit_try_num->text().toInt());

        rtu_serial_client->setConnectionParameter(QModbusDevice::SerialPortNameParameter
                                                  , ui->comboBox_serial->currentText());
        rtu_serial_client->setConnectionParameter(QModbusDevice::SerialBaudRateParameter
                                                  , ui->comboBox_baud->currentData().value<QSerialPort::BaudRate>());
        rtu_serial_client->setConnectionParameter(QModbusDevice::SerialStopBitsParameter
                                                  , ui->comboBox_stop->currentData().value<QSerialPort::StopBits>());
        rtu_serial_client->setConnectionParameter(QModbusDevice::SerialDataBitsParameter
                                                  , ui->comboBox_data->currentData().value<QSerialPort::DataBits>());
        rtu_serial_client->setConnectionParameter(QModbusDevice::SerialParityParameter
                                                  , ui->comboBox_parity->currentData().value<QSerialPort::Parity>());
        if(!rtu_serial_client->connectDevice()) {
            ui->textBrowser->append("rtu_serial_client connect is failed");
            return;
        }

        ui->textBrowser->append("rtu_serial_client connect success");
    });

    // Register and Coils Read
    connect(ui->btn_read, &QPushButton::clicked, this, [this]() {
        if (rtu_serial_client->state() != QModbusDevice::ConnectedState) {
            ui->textBrowser->append("请先打开串口并连接从机！");
            return;
        }
        QModbusDataUnit *data_unit;

        if(ui->comboBox_data_type->currentIndex() == 0) {
            data_unit = new QModbusDataUnit(QModbusDataUnit::Coils, ui->lineEdit_start_address->text().toInt(), ui->lineEdit_read_num->text().toInt());
        } else if (ui->comboBox_data_type->currentIndex() == 1)
            data_unit = new QModbusDataUnit(QModbusDataUnit::DiscreteInputs, ui->lineEdit_start_address->text().toInt(), ui->lineEdit_read_num->text().toInt());
        else if (ui->comboBox_data_type->currentIndex() == 2)
            data_unit = new QModbusDataUnit(QModbusDataUnit::InputRegisters, ui->lineEdit_start_address->text().toInt(), ui->lineEdit_read_num->text().toInt());
        else if (ui->comboBox_data_type->currentIndex() == 3)
            data_unit = new QModbusDataUnit(QModbusDataUnit::HoldingRegisters, ui->lineEdit_start_address->text().toInt(), ui->lineEdit_read_num->text().toInt());
        QModbusReply *reply = rtu_serial_client->sendReadRequest(*data_unit, ui->lineEdit_slave_id->text().toInt());

        // 112 - 120
        // int startAddr = ui->lineEdit_start_address->text().toInt();
        // quint16 count = static_cast<quint16>(ui->lineEdit_read_num->text().toInt());
        // quint16 val   = static_cast<quint16>(ui->lineEdit_write_value->text().toInt());
        // int slaveId   = ui->lineEdit_slave_id->text().toInt();

        // QModbusDataUnit writeUnit(regType, startAddr, count);
        // for (quint16 i = 0; i < count; ++i) {
        //     writeUnit.setValue(i, val);
        // }

        // QModbusReply *reply = rtu_serial_client->sendWriteRequest(writeUnit, slaveId);
        recvSlaveMsg();
    });

    connect(ui->btn_write, &QPushButton::clicked, this, [this]() {
        if (rtu_serial_client->state() != QModbusDevice::ConnectedState) {
            ui->textBrowser->append("请先打开串口并连接从机！");
            return;
        }
        QModbusDataUnit *data_unit;
        if(ui->comboBox_data_type->currentIndex() == 0) {
            data_unit = new QModbusDataUnit(QModbusDataUnit::Coils, ui->lineEdit_start_address->text().toInt(), ui->lineEdit_read_num->text().toInt());
        }
        else if (ui->comboBox_data_type->currentIndex() == 3)
            data_unit = new QModbusDataUnit(QModbusDataUnit::HoldingRegisters, ui->lineEdit_start_address->text().toInt(), ui->lineEdit_read_num->text().toInt());

        for(int i = 0; i < ui->lineEdit_read_num->text().toInt(); ++i) {
            data_unit->setValue(i, ui->lineEdit_write_value->text().toInt());
        }
        QModbusReply *reply = nullptr;
        reply = rtu_serial_client->sendWriteRequest(*data_unit, ui->lineEdit_slave_id->text().toInt());

        if(reply->error() == QModbusDevice::NoError)
            ui->textBrowser->append("写入数据成功");
        else { ui->textBrowser->append("只读, 不可选中"); return; }
    });

}

MainWindow::~MainWindow()
{
    delete ui;
}

void MainWindow::recvSlaveMsg()
{
    QModbusReply *reply;
    const QModbusDataUnit recv_data = reply->result();
    for(int i = 0; i < recv_data.valueCount(); ++i) {
        quint16 data = recv_data.value(i);
        QString str = QString("读取从机数据是: %1").arg(data);
        ui->textBrowser->append(str);
    }
}
