#include "mainwindow.h"
#include "ui_mainwindow.h"

#include <QJsonObject>
#include <QJsonArray>
#include <QJsonDocument>
#include <QDebug>

MainWindow::MainWindow(QWidget *parent)
    : QMainWindow(parent)
    , ui(new Ui::MainWindow)
{
    ui->setupUi(this);

    // 1. 构造 "口味" 数组
    QJsonArray flavorArray;
    flavorArray.append("菠萝味");
    flavorArray.append("苹果味");
    flavorArray.append("草莓味");

    // 2. 构造 "生产厂家" 子对象
    QJsonObject factoryObj;
    factoryObj.insert("四川分公司", "成都市锦江区");
    factoryObj.insert("云南分公司", "曲靖市");

    // 3. 构造最外层对象，把各个字段装进去
    QJsonObject rootObj;
    rootObj.insert("商品名称", "王老吉");
    rootObj.insert("价格", 3.5);
    rootObj.insert("口味", flavorArray);
    rootObj.insert("生产厂家", factoryObj);

    // 4. 打包成 QJsonDocument 并转为 QByteArray
    QJsonDocument doc(rootObj);
    // Indented: 带缩进换行（方便阅读）；Compact: 紧凑单行（适合网络传输）
    QByteArray jsonData = doc.toJson();

    // 用 noquote() 打印，避免中文和换行被转义
    ui->textBrowser->append(jsonData);
    qDebug().noquote() << jsonData;
}

MainWindow::~MainWindow()
{
    delete ui;
}
