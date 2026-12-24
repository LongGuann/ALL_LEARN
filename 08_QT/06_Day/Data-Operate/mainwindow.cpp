#include "mainwindow.h"
#include "ui_mainwindow.h"

#include <QTableWidgetItem>
#include <QHeaderView>

#include <QSqlDatabase>
#include <QSqlQuery>
#include <QSqlError>
#include <QDebug>

MainWindow::MainWindow(QWidget *parent)
    : QMainWindow(parent)
    , ui(new Ui::MainWindow)
{
    ui->setupUi(this);

    // Install Database drive
    m_database = QSqlDatabase::addDatabase("QSQLITE");

    // Setting DB file address
    m_database.setDatabaseName("/home/longguan/Desktop/Project mamenage/ALL_LEARN/Learn/08_QT/06_Day/Data-Operate/DataBase/practice.db");

    QStringList mylist;
    mylist.append("姓名");
    mylist.append("年龄");
    mylist.append("成绩");
    ui->tableWidget->setHorizontalHeaderLabels(mylist);

    // Open DB
    if(!m_database.open()) {
        qDebug() << "DB open failed";
        return;
    } else
        qDebug() << "DB open success";

    // Create QSqlQuery Object and opearte DB
    QSqlQuery m_query(m_database);

    if(!m_query.exec("CREATE TABLE IF NOT EXISTS stu ("
                      "name TEXT ,"
                      "age int,"
                      "score float"
                      ");")
        ) {
        qDebug() << "Operate exec failed" << m_query.lastError().text();
        return;
    }
    qDebug() << "EXEC Create success";

    refreshTable();

    // Insert Student data
    connect(ui->btn_stu_insert, &QPushButton::clicked, this, [this](){
        if(ui->lineEdit_name_add == nullptr || ui->lineEdit_age_add == nullptr || ui->lineEdit_score_add == nullptr) {
            qDebug() << "Insert message is null";
            return;
        }
        QString name = ui->lineEdit_name_add->text();
        int age = ui->lineEdit_age_add->text().toInt();
        float score = ui->lineEdit_score_add->text().toFloat();
        QString cmd = QString("INSERT INTO stu VALUES ('%1', %2, %3);").arg(name).arg(age).arg(score);
        QSqlQuery m_query(m_database);

        if(!m_query.exec(cmd)) {
            qDebug() << "insert failed:" << m_query.lastError().text();
            return;
        } else {
            qDebug() << "Insert a stu values";
            qDebug()       << "Name: " << name
                    << " " << "Age: " << age
                    << " " << "Score: " << score;
        }
        refreshTable();
        clearText();
    });

    // Delete Student data with Name
    connect(ui->btn_stu_del, &QPushButton::clicked, this, [this](){
        if(ui->lineEdit_name_del == nullptr) {
            qDebug() << "Delete name message is null";
            return;
        }
        QString name = ui->lineEdit_name_del->text();
        QString cmd = QString("DELETE FROM stu WHERE name = '%1';").arg(name);
        QSqlQuery m_query(m_database);

        if(!m_query.exec(cmd)) {
            qDebug() << "Delete failed:" << m_query.lastError().text();
        } else {
            qDebug() << "Delete a stu values";
            qDebug()       << "Name: " << name << "Delete Now";
        }
        refreshTable();
        clearText();
    });

    // Updata Student data
    connect(ui->btn_stu_updata, &QPushButton::clicked, this, [this](){
        if(ui->lineEdit_name_add->text().trimmed().isEmpty() || ui->lineEdit_age_add->text().trimmed().isEmpty() || ui->lineEdit_score_add->text().trimmed().isEmpty()) {
            qDebug() << "Updata message is null";
            return;
        }
        QString name = ui->lineEdit_name_new->text();
        QString old_name = ui->lineEdit_name_old->text();
        int age = ui->lineEdit_age_new->text().toInt();
        float score = ui->lineEdit_score_new->text().toFloat();

        QString cmd = QString("UPDATE stu SET name = '%1', age = %2, score = %3 WHERE name = '%4';")
                          .arg(name).arg(age).arg(score).arg(old_name);
        QSqlQuery m_query(m_database);

        if(!m_query.exec(cmd)) {
            qDebug() << "Updata failed:" << m_query.lastError().text();
            return;
        } else
            qDebug() << "Insert a stu values\n"
                     << "name: " << old_name << "-->" << name
                     << "age: " << age
                     << "score: " << score;
        refreshTable();
        clearText();

    });

    // Inquity Message --> stu
    connect(ui->btn_stu_inquiry, &QPushButton::clicked, this, &MainWindow::refreshTable);

}

MainWindow::~MainWindow()
{
    delete ui;
}

void MainWindow::refreshTable()
{
    QSqlQuery m_query(m_database);
    if (!m_query.exec("SELECT * FROM stu;")) {
        qDebug() << "Inquiry stu failed:" << m_query.lastError().text();
        return;
    }else
        qDebug() << "Inquity stu success";

    ui->tableWidget->setRowCount(0);
    while (m_query.next()) {
        qDebug()    << "Name: " << m_query.value(0).toString()
                    << " " << "Age: " << m_query.value(1).toInt()
                    << " " << "Score: " << m_query.value(2).toFloat();
        int row = ui->tableWidget->rowCount();
        ui->tableWidget->insertRow(row);
        ui->tableWidget->setItem(row, 0, new QTableWidgetItem(m_query.value(0).toString()));
        ui->tableWidget->setItem(row, 1, new QTableWidgetItem(m_query.value(1).toString()));
        ui->tableWidget->setItem(row, 2, new QTableWidgetItem(m_query.value(2).toString()));
    }
}

void MainWindow::clearText()
{
    ui->lineEdit_name_add->clear();
    ui->lineEdit_age_add->clear();
    ui->lineEdit_score_add->clear();

    ui->lineEdit_name_del->clear();

    ui->lineEdit_name_new->clear();
    ui->lineEdit_name_old->clear();
    ui->lineEdit_age_new->clear();
    ui->lineEdit_score_new->clear();
}
