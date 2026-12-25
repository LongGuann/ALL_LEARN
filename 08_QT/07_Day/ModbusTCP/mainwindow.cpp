#include "mainwindow.h"
#include "ui_mainwindow.h"

#include <QHeaderView>
#include <QTableWidgetItem>
#include <QTime>

MainWindow::MainWindow(QWidget *parent)
    : QMainWindow(parent)
    , ui(new Ui::MainWindow)
{
    ui->setupUi(this);

    // 1. 初始化表格表头（与 ModbusRTU 保持一致）
    ui->tableWidget->setColumnCount(4);
    ui->tableWidget->setHorizontalHeaderLabels({"地址", "十六进制", "十进制", "数据区"});
    ui->tableWidget->horizontalHeader()->setSectionResizeMode(QHeaderView::Stretch);
    ui->tableWidget->setEditTriggers(QAbstractItemView::NoEditTriggers);

    // 2. 初始化数据区下拉框：显示文字给用户看，枚举值存进 userData 给代码用
    ui->comboBox_data_type->addItem("保持寄存器 (4x)", QModbusDataUnit::HoldingRegisters);
    ui->comboBox_data_type->addItem("输入寄存器 (3x)", QModbusDataUnit::InputRegisters);
    ui->comboBox_data_type->addItem("线圈 (0x)",       QModbusDataUnit::Coils);
    ui->comboBox_data_type->addItem("离散输入 (1x)",   QModbusDataUnit::DiscreteInputs);

    // 3. 创建 Modbus TCP 客户端对象（指定 this 为父对象，自动释放）
    m_tcpClient = new QModbusTcpClient(this);

    // 4. 绑定客户端状态变化和错误信号
    connect(m_tcpClient, &QModbusClient::stateChanged,
            this, &MainWindow::onStateChanged);
    connect(m_tcpClient, &QModbusClient::errorOccurred,
            this, &MainWindow::onErrorOccurred);

    // 5. 绑定界面按钮信号
    connect(ui->btn_connect, &QPushButton::clicked,
            this, &MainWindow::onConnectClicked);
    connect(ui->btn_read, &QPushButton::clicked,
            this, &MainWindow::onReadClicked);
    connect(ui->btn_write, &QPushButton::clicked,
            this, &MainWindow::onWriteClicked);
    connect(ui->btn_clear_log, &QPushButton::clicked,
            ui->textBrowser, &QTextBrowser::clear);
    connect(ui->comboBox_data_type, &QComboBox::currentIndexChanged,
            this, [this]() { updateWriteControls(); });

    // 初始界面状态
    onStateChanged(QModbusDevice::UnconnectedState);
    appendLog("Modbus TCP 调试助手已启动，请填写 IP 和端口后连接服务器。");
}

MainWindow::~MainWindow()
{
    if (m_tcpClient && m_tcpClient->state() != QModbusDevice::UnconnectedState) {
        m_tcpClient->disconnectDevice();
    }
    delete ui;
}

void MainWindow::onConnectClicked()
{
    if (!m_tcpClient) {
        return;
    }

    // 如果已连接或正在连接，再次点击则断开
    if (m_tcpClient->state() != QModbusDevice::UnconnectedState) {
        m_tcpClient->disconnectDevice();
        appendLog("已主动断开 Modbus TCP 连接。");
        return;
    }

    const QString ip = ui->lineEdit_ip->text().trimmed();
    bool portOk = false;
    const int port = ui->lineEdit_port->text().toInt(&portOk);
    const int timeout = ui->lineEdit_time->text().toInt();
    const int retries = ui->lineEdit_try_num->text().toInt();

    if (ip.isEmpty() || !portOk || port <= 0 || port > 65535) {
        appendLog("参数错误：请输入有效的 IP 地址和端口号 (1~65535)。");
        return;
    }

    // 设置超时（兜底 1000ms）与重试次数
    m_tcpClient->setTimeout(timeout > 0 ? timeout : 1000);
    m_tcpClient->setNumberOfRetries(retries >= 0 ? retries : 3);

    // 设置 Modbus TCP 连接参数：IP 地址 + 端口号
    m_tcpClient->setConnectionParameter(QModbusDevice::NetworkAddressParameter, ip);
    m_tcpClient->setConnectionParameter(QModbusDevice::NetworkPortParameter, port);

    appendLog(QString("正在连接 Modbus TCP 服务器 %1:%2 ...").arg(ip).arg(port));
    if (!m_tcpClient->connectDevice()) {
        appendLog("发起连接失败：" + m_tcpClient->errorString());
    }
}

void MainWindow::onReadClicked()
{
    if (m_tcpClient->state() != QModbusDevice::ConnectedState) {
        appendLog("请先连接 Modbus TCP 服务器！");
        return;
    }

    // 用 currentData() 直接取出当前选中数据区对应的枚举值
    const auto regType = static_cast<QModbusDataUnit::RegisterType>(
        ui->comboBox_data_type->currentData().toInt());

    bool addrOk = false;
    bool countOk = false;
    bool idOk = false;
    const int startAddr = ui->lineEdit_start_address->text().toInt(&addrOk);
    const int count = ui->lineEdit_count->text().toInt(&countOk);
    const int slaveId = ui->lineEdit_slave_id->text().toInt(&idOk);

    if (!addrOk || startAddr < 0 || !countOk || count <= 0 || !idOk || slaveId < 0 || slaveId > 247) {
        appendLog("参数错误：请检查从站 ID(0~247)、起始地址(>=0)和读取数量(>0)。");
        return;
    }

    // 栈上构造 QModbusDataUnit，避免 new 造成内存泄漏
    const QModbusDataUnit readUnit(regType, startAddr, static_cast<quint16>(count));

    // 发送异步读请求
    QModbusReply *reply = m_tcpClient->sendReadRequest(readUnit, slaveId);
    if (!reply) {
        appendLog("发送读请求失败：" + m_tcpClient->errorString());
        return;
    }

    // 把当前数据区名称挂在 reply 的动态属性上，方便回调时填入表格
    reply->setProperty("regTypeName", ui->comboBox_data_type->currentText());

    if (!reply->isFinished()) {
        connect(reply, &QModbusReply::finished, this, &MainWindow::onReadFinished);
    } else {
        // 广播请求等立即结束的情况，直接释放
        reply->deleteLater();
    }
}

void MainWindow::onReadFinished()
{
    // 通过 sender() 拿到触发 finished 信号的那一个 QModbusReply
    auto *reply = qobject_cast<QModbusReply *>(sender());
    if (!reply) {
        return;
    }

    const QString typeName = reply->property("regTypeName").toString();

    if (reply->error() == QModbusDevice::NoError) {
        const QModbusDataUnit unit = reply->result();
        ui->tableWidget->setRowCount(static_cast<int>(unit.valueCount()));

        for (qsizetype i = 0; i < unit.valueCount(); ++i) {
            const int addr = unit.startAddress() + static_cast<int>(i);
            const quint16 value = unit.value(i);
            const QString hexStr = "0x" + QString("%1").arg(value, 4, 16, QChar('0')).toUpper();

            ui->tableWidget->setItem(static_cast<int>(i), 0, new QTableWidgetItem(QString::number(addr)));
            ui->tableWidget->setItem(static_cast<int>(i), 1, new QTableWidgetItem(hexStr));
            ui->tableWidget->setItem(static_cast<int>(i), 2, new QTableWidgetItem(QString::number(value)));
            ui->tableWidget->setItem(static_cast<int>(i), 3, new QTableWidgetItem(typeName));
        }

        appendLog(QString("读取成功：[%1] 起始地址=%2，数量=%3")
                      .arg(typeName)
                      .arg(unit.startAddress())
                      .arg(unit.valueCount()));
    } else if (reply->error() == QModbusDevice::ProtocolError) {
        const int exceptionCode = static_cast<int>(reply->rawResult().exceptionCode());
        appendLog(QString("读取协议异常：%1 (异常码: 0x%2)")
                      .arg(reply->errorString())
                      .arg(exceptionCode, 2, 16, QChar('0')).toUpper());
    } else {
        appendLog("读取失败：" + reply->errorString());
    }

    // 必须释放 reply，防止内存泄漏
    reply->deleteLater();
}

void MainWindow::onWriteClicked()
{
    if (m_tcpClient->state() != QModbusDevice::ConnectedState) {
        appendLog("请先连接 Modbus TCP 服务器！");
        return;
    }

    const auto regType = static_cast<QModbusDataUnit::RegisterType>(
        ui->comboBox_data_type->currentData().toInt());

    // 只有线圈(0x)和保持寄存器(4x)允许写入
    if (regType != QModbusDataUnit::Coils && regType != QModbusDataUnit::HoldingRegisters) {
        appendLog("当前数据区为只读区，不支持写入！");
        return;
    }

    bool addrOk = false;
    bool countOk = false;
    bool valOk = false;
    bool idOk = false;
    const int startAddr = ui->lineEdit_start_address->text().toInt(&addrOk);
    const int count = ui->lineEdit_count->text().toInt(&countOk);
    const int writeVal = ui->lineEdit_write_value->text().toInt(&valOk);
    const int slaveId = ui->lineEdit_slave_id->text().toInt(&idOk);

    if (!addrOk || startAddr < 0 || !countOk || count <= 0 || !valOk || writeVal < 0 || writeVal > 65535
        || !idOk || slaveId < 0 || slaveId > 247) {
        appendLog("参数错误：请检查从站 ID、起始地址、数量与写入值(0~65535)。");
        return;
    }

    QModbusDataUnit writeUnit(regType, startAddr, static_cast<quint16>(count));
    for (int i = 0; i < count; ++i) {
        const quint16 v = (regType == QModbusDataUnit::Coils)
                              ? static_cast<quint16>(writeVal ? 1 : 0)
                              : static_cast<quint16>(writeVal);
        writeUnit.setValue(i, v);
    }

    QModbusReply *reply = m_tcpClient->sendWriteRequest(writeUnit, slaveId);
    if (!reply) {
        appendLog("发送写请求失败：" + m_tcpClient->errorString());
        return;
    }

    if (!reply->isFinished()) {
        const QString typeName = ui->comboBox_data_type->currentText();
        connect(reply, &QModbusReply::finished, this, [this, reply, typeName, startAddr, count, writeVal]() {
            if (reply->error() == QModbusDevice::NoError) {
                appendLog(QString("写入成功：[%1] 起始地址=%2，数量=%3，写入值=%4")
                              .arg(typeName).arg(startAddr).arg(count).arg(writeVal));
            } else if (reply->error() == QModbusDevice::ProtocolError) {
                const int exceptionCode = static_cast<int>(reply->rawResult().exceptionCode());
                appendLog(QString("写入协议异常：%1 (异常码: 0x%2)")
                              .arg(reply->errorString())
                              .arg(exceptionCode, 2, 16, QChar('0')).toUpper());
            } else {
                appendLog("写入失败：" + reply->errorString());
            }
            reply->deleteLater();
        });
    } else {
        // 广播写无回复，立即释放
        reply->deleteLater();
    }
}

void MainWindow::onStateChanged(QModbusDevice::State state)
{
    const bool connected = (state == QModbusDevice::ConnectedState);
    const bool unconnected = (state == QModbusDevice::UnconnectedState);

    // 连接成功后锁定 TCP 参数输入框，避免中途修改造成混淆
    ui->lineEdit_ip->setEnabled(unconnected);
    ui->lineEdit_port->setEnabled(unconnected);
    ui->lineEdit_time->setEnabled(unconnected);
    ui->lineEdit_try_num->setEnabled(unconnected);

    ui->btn_read->setEnabled(connected);
    updateWriteControls();

    if (connected) {
        ui->btn_connect->setText("断开连接");
        ui->label_status->setText("状态：已连接");
        ui->label_status->setStyleSheet("color: #16a34a; font-weight: bold;");
        appendLog("Modbus TCP 服务器连接成功！");
    } else if (state == QModbusDevice::ConnectingState) {
        ui->btn_connect->setText("取消连接");
        ui->label_status->setText("状态：正在连接...");
        ui->label_status->setStyleSheet("color: #d97706; font-weight: bold;");
    } else if (state == QModbusDevice::ClosingState) {
        ui->label_status->setText("状态：正在断开...");
    } else {
        ui->btn_connect->setText("连接服务器");
        ui->label_status->setText("状态：未连接");
        ui->label_status->setStyleSheet("color: #6b7280; font-weight: bold;");
    }
}

void MainWindow::onErrorOccurred(QModbusDevice::Error error)
{
    if (error == QModbusDevice::NoError) {
        return;
    }
    appendLog("设备错误：" + m_tcpClient->errorString());
}

void MainWindow::updateWriteControls()
{
    const bool connected = m_tcpClient && (m_tcpClient->state() == QModbusDevice::ConnectedState);
    const auto regType = static_cast<QModbusDataUnit::RegisterType>(
        ui->comboBox_data_type->currentData().toInt());
    const bool writable = (regType == QModbusDataUnit::Coils || regType == QModbusDataUnit::HoldingRegisters);

    ui->lineEdit_write_value->setEnabled(writable);
    ui->btn_write->setEnabled(connected && writable);
}

void MainWindow::appendLog(const QString &msg)
{
    const QString timeStr = QTime::currentTime().toString("HH:mm:ss.zzz");
    ui->textBrowser->append(QString("[%1] %2").arg(timeStr, msg));
}
