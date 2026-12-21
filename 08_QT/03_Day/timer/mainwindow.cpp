#include "mainwindow.h"
#include "ui_mainwindow.h"

// timer
#include <QTimer>

// gridlayout
#include <QGridLayout>

// Rand
#include <QRandomGenerator>

#include <QGuiApplication>
#include <QScreen>

MainWindow::MainWindow(QWidget *parent)
    : QMainWindow(parent)
    , ui(new Ui::MainWindow)
{
    ui->setupUi(this);
    // create a timer
    timer = new QTimer(this);
    btn_timer = new QPushButton("计时", this);

    // imgList = {
    //     ":/img/img/1.jpeg",
    //     ":/img/img/2.jpeg",
    //     ":/img/img/3.jpeg"
    // };

    // // ② 创建图片标签并放到布局里
    // imgLabel = new QLabel(this);
    // imgLabel->setFixedSize(240, 460);    // 给个固定画框大小
    // imgLabel->setScaledContents(true);   // 让图片自动铺满标签
    // imgLabel->setPixmap(QPixmap(imgList[0])); // 启动先显示第 1 张
    // grid->addWidget(imgLabel, 5, 0, 1, 2, Qt::AlignCenter);

    connect(btn_timer, &QPushButton::clicked, this, [this]() { onSwitchPage(1); });
    connect(timer, &QTimer::timeout, this, [this]() {
        // // 1. 获取当前窗口所在的屏幕（拿不到则退回主屏幕）
        // QScreen *scr = this->screen();
        // if (!scr) {
        //     scr = QGuiApplication::primaryScreen();
        // }
        // if (!scr) return;

        // // 2. 获取屏幕可用区域（自动避开任务栏/状态栏）和窗口含标题栏的尺寸
        // QRect area = scr->availableGeometry();
        // QSize winSize = this->frameGeometry().size();

        // // 3. 计算可移动的最大偏移量，防止窗口跑出屏幕外
        // int maxX = qMax(0, area.width() - winSize.width());
        // int maxY = qMax(0, area.height() - winSize.height());

        // // 4. 生成 [0, maxX] 和 [0, maxY] 范围内的随机坐标
        // int x = area.x() + (maxX > 0 ? QRandomGenerator::global()->bounded(maxX + 1) : 0);
        // int y = area.y() + (maxY > 0 ? QRandomGenerator::global()->bounded(maxY + 1) : 0);

        // // 5. 移动主窗口
        // this->move(x, y);

        ++number_timer;
        ui->lcdNumber->display(number_timer);
        // rand address
        rand_num_x = QRandomGenerator::global()->bounded(300);
        rand_num_y = QRandomGenerator::global()->bounded(300);
        ui->lcdNumber->setGeometry(rand_num_x, rand_num_y, 500, 200);

        qDebug() << "定时 "<< number_timer << "s";

    });
    // start timer
    timer->start(1000);

}

MainWindow::~MainWindow()
{
    delete ui;
}

void MainWindow::onSwitchPage(int pageIndex) {
    if(pageIndex == 1) {
        if (timer->isActive()) {
            timer->stop();
            qDebug() << "定时器已暂停";
            btn_timer->setText("继续");
        } else {
            timer->start(); // 用之前设好的间隔继续跑
            qDebug() << "定时器已继续";
            btn_timer->setText("暂停");
        }
    }
}
