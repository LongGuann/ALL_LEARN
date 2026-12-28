#include "mainwindow.h"
#include "ui_mainwindow.h"

#include <QDebug>

MainWindow::MainWindow(QWidget *parent)
    : QMainWindow(parent)
    , ui(new Ui::MainWindow)
{
    ui->setupUi(this);

    // 获取Can插件并写入comboBox列表
    m_can = QCanBus::instance();

    can_plugs = m_can->plugins();

    ui->comboBox_can->addItems(can_plugs);

    ui->comboBox_baud->addItem("500000", 500000);
    ui->comboBox_baud->addItem("1000000", 1000000);
    ui->comboBox_baud->setCurrentText("500000");
    // bool true --> open CAN FD, false --> Use CAN2.0
    ui->comboBox_fd_key->addItem("true", true);
    ui->comboBox_fd_key->addItem("false", false);
    ui->comboBox_fd_key->setCurrentText("true");

    // 刷新接口列表
    connect(ui->comboBox_can, &QComboBox::currentTextChanged, this, &MainWindow::checkList);
    // 连接
    connect(ui->btn_link, &QPushButton::clicked, this, &MainWindow::onClieckLink);
    // 断开连接
    connect(ui->btn_unlink, &QPushButton::clicked, this, &MainWindow::onClieckunLink);
    // 发送
    connect(ui->btn_send, &QPushButton::clicked, this, &MainWindow::onSendbtClicked);

    // 启动时根据默认插件主动刷新一次接口列表
    checkList();
}

MainWindow::~MainWindow()
{
    if (m_device) {
        if (m_device->state() != QCanBusDevice::UnconnectedState) {
            m_device->disconnectDevice();
        }
        delete m_device;
        m_device = nullptr;
    }
    delete ui;
}

void MainWindow::checkList()
{
    QString errorString;
    const QList<QCanBusDeviceInfo> devices =
        QCanBus::instance()->availableDevices(ui->comboBox_can->currentText(), &errorString);

    if (!errorString.isEmpty()) {
        qWarning() << "获取可用CAN接口失败:" << errorString;
    }

    ui->comboBox_interface->clear();
    for (const QCanBusDeviceInfo &info : devices) {
        ui->comboBox_interface->addItem(info.name());
    }
}

void MainWindow::onClieckLink()
{
    // 若已有旧设备实例，先断开并释放，避免重复点击造成泄漏
    if (m_device) {
        if (m_device->state() != QCanBusDevice::UnconnectedState) {
            m_device->disconnectDevice();
        }
        m_device->deleteLater();
        m_device = nullptr;
    }

    QString errorString;
    const QString plugin = ui->comboBox_can->currentText();
    const QString interfaceName = ui->comboBox_interface->currentText();

    m_device = QCanBus::instance()->createDevice(plugin, interfaceName, &errorString);
    if (!m_device) {
        qWarning() << "创建CAN设备失败:" << errorString;
        return;
    }

    // 必须在 createDevice 成功后绑定信号，再调用 connectDevice
    connect(m_device, &QCanBusDevice::framesReceived, this, &MainWindow::recvCanData);
    connect(m_device, &QCanBusDevice::errorOccurred, this, [this](QCanBusDevice::CanBusError error) {
        if (error != QCanBusDevice::NoError && m_device) {
            qWarning() << "CAN通信错误:" << m_device->errorString();
        }
    });

    // Linux socketcan 的波特率由系统层 ip link 控制，其他插件可通过 BitRateKey 设置
    if (plugin != QStringLiteral("socketcan")) {
        m_device->setConfigurationParameter(QCanBusDevice::BitRateKey,
                                            ui->comboBox_baud->currentData());
    }
    m_device->setConfigurationParameter(QCanBusDevice::CanFdKey,
                                        ui->comboBox_fd_key->currentData());

    if (!m_device->connectDevice()) {
        qWarning() << "连接CAN设备失败:" << m_device->errorString();
        m_device->deleteLater();
        m_device = nullptr;
        return;
    }
    qDebug() << "connect success:" << plugin << interfaceName;
}

void MainWindow::onClieckunLink()
{
    if (!m_device) {
        return;
    }
    if (m_device->state() != QCanBusDevice::UnconnectedState) {
        m_device->disconnectDevice();
    }
    m_device->deleteLater();
    m_device = nullptr;
    qDebug() << "CAN device disconnected";
}

void MainWindow::onSendbtClicked()
{
    if (!m_device || m_device->state() != QCanBusDevice::ConnectedState) {
        qWarning() << "CAN设备未连接，无法发送";
        return;
    }

    bool ok = false;
    const QString id = ui->lineEdit_data_id->text().trimmed();
    const uint frameId = id.toUInt(&ok, 16);
    if (!ok) {
        qWarning() << "无效的十六进制帧ID:" << id;
        return;
    }

    QCanBusFrame frame;
    frame.setFrameId(frameId);
    if (frameId > 0x7FF) {
        frame.setExtendedFrameFormat(true);
    }
    const QString data = ui->lineEdit_true_data->text();
    frame.setPayload(data.toUtf8());

    if (!m_device->writeFrame(frame)) {
        qWarning() << "发送CAN帧失败:" << m_device->errorString();
    }
}

void MainWindow::recvCanData()
{
    while (m_device && m_device->framesAvailable() > 0) {
        const QCanBusFrame recv_frame = m_device->readFrame();
        const QByteArray recv_msg = recv_frame.payload().toHex(' ').toUpper();
        const QString line = QStringLiteral("ID: 0x%1  DLC: %2  Data: %3")
                                 .arg(recv_frame.frameId(), 0, 16)
                                 .arg(recv_frame.payload().size())
                                 .arg(QString::fromLatin1(recv_msg));
        qDebug() << "收到的有效数据是:" << line;
        ui->textBrowser->append(line);
    }
}


