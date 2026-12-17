#include "mainwindow.h"
#include "ui_mainwindow.h"
#include <QLabel>
#include <QFont>
#include <QLineEdit>
#include <QPushButton>
#include <QDebug>
#include <QDateTime>
#include <QRandomGenerator>
#include <QTextBrowser>
#include "logger.h"

MainWindow::MainWindow(QWidget *parent)
    : QMainWindow(parent)
    , ui(new Ui::MainWindow)
{
    ui->setupUi(this);

    this->setWindowTitle("Log print System");

    QFont myFont("汉仪文黑", 18);

    // 主标题
    QLabel *title = new QLabel("Log-based Printing System", this);
    title->setGeometry(200, 50, 350, 50);
    title->setFont(myFont);

    // 副标题
    QLabel *title_display = new QLabel("Display Current Log Information", this);
    title_display->setFont(myFont);
    title_display->setGeometry(100, 150, 400, 50);

    // 显示框
    QTextBrowser *dis_browser = new QTextBrowser(this);
    dis_browser->setGeometry(100, 200, 600, 400);

    Logger m_logger;
    m_logger.setBrowser(dis_browser);
    m_logger.debug("MainWindow", "我正在调试程序");
    m_logger.info("MainWindow", "我程序启动了，正常运行中");
    m_logger.warning("MainWindow", "程序中定义了没有使用的变量");
    m_logger.critical("MainWindow", "程序访问了非法内存，崩溃了");

}

MainWindow::~MainWindow()
{
    delete ui;
}
