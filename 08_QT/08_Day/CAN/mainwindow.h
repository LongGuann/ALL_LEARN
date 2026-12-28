#ifndef MAINWINDOW_H
#define MAINWINDOW_H

#include <QMainWindow>
#include <QCanBus>
#include <QCanBusDevice>
#include <QCanBusDeviceInfo>
#include <QCanBusFrame>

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

    void checkList();
    void onClieckLink();
    void onClieckunLink();
    void onSendbtClicked();
    void recvCanData();

    // 获取CanBus插件
    QCanBus *m_can = nullptr;
    QStringList can_plugs;

    // 连接CanBus
    QCanBusDevice *m_device = nullptr;
};
#endif // MAINWINDOW_H
