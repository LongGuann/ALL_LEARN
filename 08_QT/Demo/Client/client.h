#ifndef CLIENT_H
#define CLIENT_H

#include <QMainWindow>
#include "network/tcp_client.h"

class QLabel;
class QTimer;
class QListWidget;
class QPushButton;
class CameraWorker;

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

    enum class Mode {
        Attendance = 0, ///< 考勤模式：主推「上班打卡」按钮，用于员工日常考勤
        AccessGate = 1  ///< 门禁模式：主推「门禁刷脸开锁」按钮，用于通道出入核验
    };

private:
    Ui::Client *ui;
    void buildUi();
    // 刷新时钟
    void updateClock();

    void initCamera();

    // log提示添加
    void appendLog(const QString &msg, bool isError = false);

    // 初始化按钮信号
    void initConnections();
    // 更新界面模式
    void applyMode(Mode mode);
    // 点击时候触发抓拍, 三个按钮公用函数
    void handleCaptureAction(const QString &msg);
    Mode m_mode = Mode::Attendance;

    void initNetwork();
    void handleServerMessage(const QJsonObject &msg);
    tcpClient *m_tcpClient = nullptr;

    void onRegisterClicked();
    void onLeaveClicked();
    void onResignClicked();
    void onAdvanceClicked();
    void sendApply(const QString &applyType, const QString &empNo, const QString &name,
                   const QJsonObject &payload, const QByteArray &jpeg = {});

    // 摄像头
    CameraWorker *m_cameraWorker = nullptr;

    // 顶部标题栏控件
    QLabel *m_lblTcpStatus = nullptr;
    QLabel *m_lblClock = nullptr;
    QPushButton *m_btnAttendanceMode = nullptr;
    QPushButton *m_btnAccessMode = nullptr;

    QTimer *m_clockTimer = nullptr;             ///< 1000ms 周期定时器，驱动时钟每秒刷新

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
