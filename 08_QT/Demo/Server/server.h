#ifndef SERVER_H
#define SERVER_H

#include <QHash>
#include <QMainWindow>
#include <QStringList>
#include "db/database_manager.h"
#include "face/face_engine.h"

class QCalendarWidget;
class QJsonObject;
class QLabel;
class QListWidget;
class QPushButton;
class QSlider;
class QTabWidget;
class QTableWidget;
class QTcpSocket;
class QTextEdit;
class tcpServer;

QT_BEGIN_NAMESPACE
namespace Ui {
class Server;
}
QT_END_NAMESPACE

class Server : public QMainWindow
{
    Q_OBJECT

public:
    explicit Server(QWidget *parent = nullptr);
    ~Server() override;

private:
    Ui::Server *ui;
    void buildUi();
    void initDB();
    void initFaceEngine();
    void initNetwork();
    void updateListenStatus();
    void handleClientMessage(QTcpSocket *client, const QJsonObject &msg);

    // 刷新
    void refreshBroadcastHistory();
    void refreshGalleryCount();
    void refreshDailyAttendance(const QDate &date);

    QTableWidget *createTable(const QStringList &headers, QWidget *parent);

    tcpServer *m_tcpServer = nullptr;

    DatabaseManager *m_db = nullptr;
    FaceEngine m_faceEngine;

    void refreshApprovalTables();
    QWidget *createActionButtons(const ApprovalRecord &rec);
    void handleApprovalAction(const ApprovalRecord &rec, bool approve);

    QHash<QString, qint64> m_lastVerifyMs; // key: "工号_动作", 60 秒防连刷

    // 顶部标题栏控件
    QLabel *m_lblListenStatus = nullptr;
    QLabel *m_lblModelBadge = nullptr;
    QLabel *m_lblGalleryCount = nullptr;

    // 上半区左侧：待办审批队列
    QTabWidget *m_approvalTabs = nullptr;
    QTableWidget *m_tblRegister = nullptr;
    QTableWidget *m_tblLeave = nullptr;
    QTableWidget *m_tblResign = nullptr;
    QTableWidget *m_tblAdvance = nullptr;

    // 上半区右侧：全员广播 & 模型参数
    QTextEdit *m_txtBroadcast = nullptr;
    QPushButton *m_btnSendBroadcast = nullptr;
    QListWidget *m_listBroadcastHistory = nullptr;
    QLabel *m_lblThresholdVal = nullptr;
    QSlider *m_sliderThreshold = nullptr;

    // 下半区左侧：考勤日历
    QCalendarWidget *m_calendar = nullptr;

    // 下半区右侧：员工档案与当日考勤明细
    QLabel *m_lblSelectedDateTitle = nullptr;
    QLabel *m_lblStatNormal = nullptr;
    QLabel *m_lblStatWarning = nullptr;
    QLabel *m_lblStatAbsent = nullptr;
    QTableWidget *m_tblEmployees = nullptr;
};
#endif // SERVER_H
