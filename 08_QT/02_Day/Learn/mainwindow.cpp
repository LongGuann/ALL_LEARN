#include "mainwindow.h"
#include "ui_mainwindow.h"

#include <QDebug>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QPushButton>
#include <QVBoxLayout>
#include <QGridLayout>
#include <QTimer>
#include <QPixmap>
#include <QStackedWidget>

MainWindow::MainWindow(QWidget *parent)
    : QMainWindow(parent)
    , ui(new Ui::MainWindow)
{
    ui->setupUi(this);
    // connect(ui->pushButton, &QPushButton::clicked, this, &MainWindow::onPushButtonClicked);
    // connect(ui->pushButton_2, &QPushButton::clicked, this, &MainWindow::onPushButton_2Clicked);
    connect(ui->actionsetting, &QAction::toggled, this, [this]() { onActionsettingToggled(true); });
    connect(ui->pushButton, &QPushButton::clicked, this, [this]() { onSwitchPage(3); });
    connect(ui->pushButton_2, &QPushButton::clicked, this, [this]() { onSwitchPage(4); });

    setWindowTitle("Qt6 信号与槽练习");
    resize(460, 220);

    // 创建标签
    QLabel *Title = new QLabel(this);
    // 设置标签文字
    Title->setText("欢迎来到管理系统");
    //Title->setGeometry(300, 50, 250, 50);
    // 设置字体
    QFont myFont_18("汉仪文黑", 18);
    Title->setFont(myFont_18);

    QFont myFont_df("汉仪文黑");
    // 设置两个输入窗口
    QLineEdit *UserName = new QLineEdit(this);
    // QLineEdit *PassWd = new QLineEdit(this);
    // 设置隐藏和显示按钮
    dis_and_hide = new QPushButton(this);
    dis_and_hide->setText("显示");
    dis_and_hide->setFont(myFont_df);
    //dis_and_hide->setGeometry(465, 180, 60, 40);
    // connect(信号发送者, 信号, 信号接收者, 槽函数);
    // 新式写法
    // connect(dis_and_hide, &QPushButton::clicked, this, &MainWindow::onClicked);
    // 老式写法
    // connect(dis_and_hid, SIGNAL(clicked(), this, SLOT(conClicked)));
    // Lambda写法
    // connect(dis_and_hid, &QPushButton::clicked, this, [](){qDebug() << "Lambda"});

    // 多按钮操作
    connect(dis_and_hide, &QPushButton::clicked, this, [this]() { onSwitchPage(1); });
    PassWd = new QLineEdit(this);
    UserName->setPlaceholderText("请输入用户名");
    PassWd->setPlaceholderText("请输入密码");

    //UserName->setGeometry(300, 100, 150, 40);
    //PassWd->setGeometry(300, 180, 150, 40);

    PassWd->setEchoMode(QLineEdit::Password);
    PassWd->setMaxLength(5);

    // 触发单行输入框的信号
    connect(UserName, &QLineEdit::textChanged, this, &MainWindow::onTextChanged);

    // 设置两个按钮, 登陆注册?
    QPushButton *Login = new QPushButton(this);
    QPushButton *Register = new QPushButton(this);

    Login->setText("登陆");
    Login->setFont(myFont_18);
    //Login->setGeometry(300, 240, 80, 40);

    Register->setText("注册");
    Register->setFont(myFont_18);
    //Register->setGeometry(400, 240, 80, 40);

    // 1. 创建栅格布局对象并绑定父容器
    //    - 在 QMainWindow 中：必须绑到 ui->centralwidget（不能绑 this）
    //    - 在普通 QWidget 中：直接 new QGridLayout(this)
    QGridLayout *grid = new QGridLayout(ui->centralwidget);

    // 2. 按 (行, 列) 或 (行, 列, 跨行数, 跨列数) 放入控件（不要再对它们调用 setGeometry）
    grid->addWidget(Title,        0, 0, 1, 2); // 第 0 行第 0 列，横向跨 2 列
    grid->addWidget(UserName,     1, 0, 1, 2); // 第 1 行，跨 2 列
    grid->addWidget(PassWd,       2, 0);       // 第 2 行第 0 列
    grid->addWidget(dis_and_hide, 2, 1);       // 第 2 行第 1 列
    grid->addWidget(Login,        3, 0);       // 第 3 行第 0 列
    grid->addWidget(Register,     3, 1);       // 第 3 行第 1 列

    // 创建定时器button
    timerBtn = new QPushButton(this);
    timerBtn->setFont(myFont_df);
    timerBtn->setText("暂停");
    grid->addWidget(timerBtn, 4, 0, 1, 2); // 放到第 4 行，横跨 2 列
    // connect(timerBtn, &QPushButton::clicked, this, &MainWindow::onClicked);

    // 多按钮操作
    connect(timerBtn, &QPushButton::clicked, this, [this]() { onSwitchPage(2); });
    // 如果想在别的槽函数（比如“暂停按钮”）里控制这个定时器，一定要把 QTimer *m_timer 写成类的成员变量
    //（和刚才把 PassWd 放进 .h 一样）
    timer = new QTimer(this);
    // 绑定定时事件, 通过lambda函数设置qDebug打印定时到后触发的事件
    connect(timer, &QTimer::timeout, this, [this]() { qDebug() << "定时1s"; });
    // 启动定时器, 每1000ms执行一次定时事件
    timer->start(1000);

    // 如果仅作一次延迟执行
    QTimer::singleShot(2000, this, [](){ qDebug() << "两秒了哦--> 仅执行一次"; });

    // ① 填入你的资源图片路径（右键资源树里的图片 -> 复制路径）
    imgList = {
        ":/img/img/1.jpeg",
        ":/img/img/2.jpeg",
        ":/img/img/3.jpeg"
    };

    // ② 创建图片标签并放到布局里
    imgLabel = new QLabel(this);
    imgLabel->setFixedSize(240, 460);    // 给个固定画框大小
    imgLabel->setScaledContents(true);   // 让图片自动铺满标签
    imgLabel->setPixmap(QPixmap(imgList[0])); // 启动先显示第 1 张
    grid->addWidget(imgLabel, 5, 0, 1, 2, Qt::AlignCenter);

    // ③ 定时器每 1 秒切一次图（直接复用你刚才那个 timer！）
    connect(timer, &QTimer::timeout, this, [this]() {
        // TODO 1: 让 imgIndex 循环 +1（用 % 取余防止越界）
        imgIndex = (imgIndex + 1) % imgList.size(); // 播完最后一张自动回到 0
        // TODO 2: 用 imgLabel->setPixmap(QPixmap(...)) 显示当前下标的图片
        imgLabel->setPixmap(QPixmap(imgList[imgIndex]));
    });

    // 工具栏
    QPushButton *bt = new QPushButton("格式刷");
    QLineEdit *ql = new QLineEdit();
    ui->toolBar->addWidget(bt);
    ui->toolBar->addWidget(ql);

    // 状态栏显示信息

    // 表格
    grid->addWidget(ui->tableWidget, 5, 3, 2, 2); // 放到第 5 行，横跨 2 列
    ui->tableWidget->setColumnCount(2);
    QStringList mylist;
    mylist.append("t1");
    mylist.append("t2");
    mylist.append("t3");
    ui->tableWidget->setHorizontalHeaderLabels(mylist);

    ui->tableWidget->setRowCount(14);

    grid->addWidget(ui->stackedWidget, 1, 3, 4, 5);
    grid->addWidget(ui->pushButton, 2, 3, 3, 1);
    grid->addWidget(ui->pushButton_2, 2, 4, 3, 1);

}

MainWindow::~MainWindow()
{
    delete ui;
}

// 跟随但行输入框的信号对应槽函数
void MainWindow::onTextChanged(const QString& text) {
    qDebug() << text;
}

void MainWindow::onClicked() {
    if(PassWd->echoMode() == QLineEdit::Password){
        PassWd->setEchoMode(QLineEdit::Normal);
        dis_and_hide->setText("隐藏");
        qDebug() << "按钮: 隐藏";
    } else {
        PassWd->setEchoMode(QLineEdit::Password);
        dis_and_hide->setText("显示");
        qDebug() << "按钮: 显示";
    }
}

// 槽函数（接收一个编号或文字）
void MainWindow::onSwitchPage(int pageIndex)
{
    if(pageIndex == 1) {
        if(PassWd->echoMode() == QLineEdit::Password){
            PassWd->setEchoMode(QLineEdit::Normal);
            dis_and_hide->setText("隐藏");
            qDebug() << "按钮: 隐藏";
        } else {
            PassWd->setEchoMode(QLineEdit::Password);
            dis_and_hide->setText("显示");
            qDebug() << "按钮: 显示";
        }
    }
    if(pageIndex == 2) {
        if (timer->isActive()) {
            timer->stop();
            qDebug() << "定时器已暂停";
            timerBtn->setText("继续");
        } else {
            timer->start(); // 用之前设好的间隔继续跑
            qDebug() << "定时器已继续";
            timerBtn->setText("暂停");
        }
    }
    if(pageIndex == 3) {
        ui->stackedWidget->setCurrentIndex(widgetIndex);
        int num = ui->stackedWidget->count();

        if(widgetIndex < num - 1) widgetIndex++;
        else widgetIndex = 0;
    }
    if(pageIndex == 4) {
        ui->stackedWidget->setCurrentIndex(widgetIndex);
        int num = ui->stackedWidget->count();

        if(widgetIndex > 0) --widgetIndex;
        else widgetIndex = num - 1;
    }
}

void MainWindow::onActionsettingToggled(bool arg1)
{
    qDebug() << "click setting btn";
}


