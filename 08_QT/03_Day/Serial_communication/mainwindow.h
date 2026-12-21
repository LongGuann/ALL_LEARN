#ifndef MAINWINDOW_H
#define MAINWINDOW_H

#include <QMainWindow>

#include <QSerialPortInfo>
#include <QSerialPort>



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

    void onLinkbtClicked();
    void onSendbtClicked();
    void recvSerialMsg();

    void setPortConfigEnable(bool enabled);

private:
    Ui::MainWindow *ui;

    QSerialPort *serial_port;

};
#endif // MAINWINDOW_H
