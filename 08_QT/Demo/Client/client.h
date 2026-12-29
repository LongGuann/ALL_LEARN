#ifndef CLIENT_H
#define CLIENT_H

#include <QMainWindow>

class QLabel;
class QListWidget;
class QPushButton;

QT_BEGIN_NAMESPACE
namespace Ui {
class Client;
}
QT_END_NAMESPACE

class Client : public QMainWindow
{
    Q_OBJECT

public:
    explicit Client(QWidget *parent = nullptr);
    ~Client() override;

private:
    Ui::Client *ui;
    void buildUi();

    // 顶部标题栏控件
    QLabel *m_lblTcpStatus = nullptr;
    QLabel *m_lblClock = nullptr;
    QPushButton *m_btnAttendanceMode = nullptr;
    QPushButton *m_btnAccessMode = nullptr;

    // 广播条
    QLabel *m_lblBroadcast = nullptr;

    // 左侧：摄像头卡片控件（后续接入摄像头画面与状态刷新直接用这些指针）
    QLabel *m_lblVideoTitle = nullptr;
    QLabel *m_lblDetectorHint = nullptr;
    QLabel *m_lblVideoPreview = nullptr;
    QLabel *m_lblRecBadge = nullptr;
    QLabel *m_lblRecMessage = nullptr;
    QLabel *m_lblRecScore = nullptr;

    // 左侧底部：三个主操作按钮（后续 connect clicked 触发拍照/核验）
    QPushButton *m_btnClockIn = nullptr;
    QPushButton *m_btnClockOut = nullptr;
    QPushButton *m_btnGateVerify = nullptr;

    // 右侧：员工自助业务按钮 & 本机操作回执列表
    QPushButton *m_btnRegister = nullptr;
    QPushButton *m_btnLeave = nullptr;
    QPushButton *m_btnResign = nullptr;
    QPushButton *m_btnAdvance = nullptr;
    QListWidget *m_listLogs = nullptr;
};
#endif // CLIENT_H
