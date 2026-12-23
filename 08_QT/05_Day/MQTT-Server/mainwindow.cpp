#include "mainwindow.h"
#include "ui_mainwindow.h"

#include <QMqttClient>
#include <QMessageBox>
#include <QDateTime>
#include <QDebug>

MainWindow::MainWindow(QWidget *parent)
    : QMainWindow(parent)
    , ui(new Ui::MainWindow)
{
    ui->setupUi(this);

    ui->lineEdit_mqtt_server_web->setPlaceholderText("bemfa.com");
    ui->lineEdit_mqtt_server->setPlaceholderText("9501");
    ui->lineEdit_client_id->setPlaceholderText("输入巴法云私钥");

    ui->label_connect->setStyleSheet("background-color: #e74c3c; border-radius: 10px;");

    // 为新的客户端申请空间
    client = new QMqttClient(this);
    // 版本控制
    client->setProtocolVersion(QMqttClient::MQTT_3_1_1);
    // 保持连接时间选择
    client->setKeepAlive(60);

    // 连接槽, 反馈连接成功信息
    connect(client, &QMqttClient::connected, this, [this]() {
        ui->label_connect_illustrate->setText("Success Connect");
        ui->label_connect->setStyleSheet("background-color: #2ecc71; border-radius: 10px;");
        ui->textBrowser->append("【系统】巴法云连接成功！");
        QMessageBox::question(this, "Success", "Success Connect");
    });
    // 取消连接槽, 反馈关闭连接信息
    connect(client, &QMqttClient::disconnected, this, [this]() {
        ui->label_connect_illustrate->setText("DisConnect");
        ui->label_connect->setStyleSheet("background-color: #e74c3c; border-radius: 10px;");
        ui->textBrowser->append("【系统】已断开连接");
    });
    // 接受信息槽, 反馈受到信息内容
    connect(client, &QMqttClient::messageReceived, this,
            [this](const QByteArray &message, const QMqttTopicName &topic) {
                QDateTime datetime = QDateTime::currentDateTime();
                QString str = datetime.toString("yyyy-MM-dd HH:mm:ss");
                ui->textBrowser->append(
                    QString("收到主题: %1 | 内容: %2 | 时间: %3")
                        .arg(topic.name(), QString::fromUtf8(message), str));
            });
    // 连接按钮和关闭连接按钮, 控制MQTT的连接
    connect(ui->btn_connect, &QPushButton::clicked, this, [this]() { onBtn_connectClicked(1); });
    connect(ui->btn_disconnect, &QPushButton::clicked, this, [this]() { onBtn_connectClicked(2); });
    // 订阅按钮, 订阅MQTT的连接
    connect(ui->btn_topic, &QPushButton::clicked, this, [this]() {
        if (client->state() != QMqttClient::Connected) {
            ui->textBrowser->append("【提示】请先连接服务器再订阅！");
            return;
        }
        QString topic = ui->lineEdit_topic->text().trimmed();
        if (topic.isEmpty()) return;
        client->subscribe(QMqttTopicFilter(topic), 0);
        ui->textBrowser->append("【订阅】" + topic);
    });
    // 取消订阅按钮
    connect(ui->btn_distopic, &QPushButton::clicked, this, [this]() {
        QString topic = ui->lineEdit_topic->text().trimmed();
        if (topic.isEmpty()) return;
        client->unsubscribe(QMqttTopicFilter(topic));
        ui->textBrowser->append("【取消订阅】" + topic);
    });
    // 发布数据标签
    connect(ui->lineEdit_post_data, &QLineEdit::returnPressed, this, [this]() {
        if (client->state() != QMqttClient::Connected) {
            ui->textBrowser->append("【提示】请先连接服务器再发布！");
            return;
        }
        QString topic = ui->lineEdit_post_topic->text().trimmed();
        QByteArray data = ui->lineEdit_post_data->text().toUtf8();
        if (topic.isEmpty()) return;

        client->publish(QMqttTopicName(topic), data, 0);
        ui->textBrowser->append(QString("【发布】主题: %1 | 内容: %2").arg(topic, QString::fromUtf8(data)));
    });

}

MainWindow::~MainWindow()
{
    delete ui;
}

void MainWindow::onBtn_connectClicked(int index)
{
    // 按下connect btn时连接MQTT服务器
    if (index == 1) {
        // 提取关键内容字符串 网址:端口号:密钥
        QString host = ui->lineEdit_mqtt_server_web->text().trimmed();
        bool ok = false;
        quint16 port = ui->lineEdit_mqtt_server->text().trimmed().toUShort(&ok);
        QString clientId = ui->lineEdit_client_id->text().trimmed();

        if (host.isEmpty() || !ok || port == 0 || clientId.isEmpty()) {
            ui->textBrowser->append("【错误】请正确填写服务器地址、端口号和 Client-ID！");
            return;
        }
        // 向MQTT传入提取信息
        client->setHostname(host);
        client->setPort(port);
        client->setClientId(clientId);
        // 提取成功后发起MQTT连接
        client->connectToHost(); // 关键：发起连接
    } else if (index == 2) {
        client->disconnectFromHost(); // 关键：断开连接
    }
}


