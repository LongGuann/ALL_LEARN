#ifndef MAINWINDOW_H
#define MAINWINDOW_H

#include <QMainWindow>


#include <QModbusRtuSerialClient>
#include <QModbusDataUnit>
#include <QModbusReply>

#include <QDebug>

QT_BEGIN_NAMESPACE
namespace Ui {
class MainWindow;
}
QT_END_NAMESPACE

class MainWindow : public QMainWindow
{
    Q_OBJECT

public:
    explicit MainWindow(QWidget *parent = nullptr);
    ~MainWindow() override;


private:
    Ui::MainWindow *ui;

    QModbusRtuSerialClient *rtu_serial_client = nullptr;


    void recvSlaveMsg();

};
#endif // MAINWINDOW_H
