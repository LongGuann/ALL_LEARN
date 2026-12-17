#include "mainwindow.h"
#include "ui_mainwindow.h"
#include <QLabel>
#include <QFont>
#include <QLineEdit>
#include <QPushButton>
#include <QDebug>
#include <QDateTime>
#include <QRandomGenerator>
MainWindow::MainWindow(QWidget *parent)
    : QMainWindow(parent)
    , ui(new Ui::MainWindow)
{
    ui->setupUi(this);

    this->setWindowTitle("登陆页面");
    // 创建标签
    QLabel *Title = new QLabel(this);
    // 设置标签文字
    Title->setText("欢迎来到管理系统");
    Title->setGeometry(300, 50, 250, 50);
    // 设置字体
    QFont myFont("汉仪文黑", 18);
    Title->setFont(myFont);
    // 设置两个输入窗口
    QLineEdit *UserName = new QLineEdit(this);
    QLineEdit *PassWd = new QLineEdit(this);

    UserName->setPlaceholderText("请输入用户名");
    PassWd->setPlaceholderText("请输入密码");

    UserName->setGeometry(300, 100, 150, 40);
    PassWd->setGeometry(300, 180, 150, 40);

    PassWd->setEchoMode(QLineEdit::Password);
    PassWd->setMaxLength(5);

    // 设置两个按钮, 登陆注册?
    QPushButton *Login = new QPushButton(this);
    QPushButton *Register = new QPushButton(this);

    Login->setText("登陆");
    Login->setFont(myFont);
    Login->setGeometry(300, 240, 80, 40);

    Register->setText("注册");
    Register->setFont(myFont);
    Register->setGeometry(400, 240, 80, 40);

    // 字符串拼接
    int n1 = 2026;
    float n2 = 66.6;
    char n3[20] = "新年快乐";
    QString str1 = QString("%1, %2, %3").arg(n1).arg(n3).arg(n2);

    qDebug() << str1;

    // 字符串拆分
    QString str2 = "12/17/2026";
    QStringList mylist = str2.split("/");   // 以'/'作为拆分标准
    for(int i = 0; i < mylist.size(); ++i)
        qDebug() << mylist.at(i);

    // 字符串转整数/小数
    QString str3 = "123";
    int result = str3.toInt();
    qDebug() << result;

    QString str4 = "456";
    double result2 = str4.toDouble();
    qDebug() << result2;

    // 整数,  小数转字符串
    int n4 = 345;
    QString str5 = QString::number(n4); // numbe --> 静态方法
    qDebug() << str5;

    // 生成随机数
    int n5 = QRandomGenerator::global()->bounded(100);
    qDebug() << n5;

    // 获取系统日期和时间
    QDateTime datetime = QDateTime::currentDateTime();
    qDebug() << datetime.toString("MM-dd-yy HH:mm:ss");
    QString str6 = datetime.toString("MM-dd-yy HH:mm:ss");

    // 时钟显示
    ui->lcdNumber->display(str6);

    // 文本显示
    ui->textBrowser->append("zhejiushishijishang");


}

MainWindow::~MainWindow()
{
    delete ui;
}
