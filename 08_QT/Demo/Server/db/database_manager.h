#ifndef DATABASE_MANAGER_H
#define DATABASE_MANAGER_H

#include <QObject>
#include <QSqlDatabase>
#include <QSqlQuery>
#include <QSqlError>
#include <QVector>
#include <QString>
#include <QByteArray>
#include <QDate>

// 1. 广播记录（对应 m_listBroadcastHistory）
struct BroadcastRecord {
    int id = 0;
    QString content;
    int sentCount = 0;
    QString createdAt;
};

// 2. 员工档案（入库 & 后续人脸底库加载用）
struct EmployeeRecord {
    QString empNo;
    QString name;
    QString idCard;
    QString phone;
    QString address;
    QByteArray faceFeature; // 128D float 特征，512 字节
    bool isActive = true;
};

// 3. 某天员工考勤行（刚好对应 m_tblEmployees 的 7 列）
struct DailyAttendanceRow {
    QString empNo;
    QString name;
    QString idCard;
    QString phone;
    QString address;
    bool hasFeature = false;
    QString clockInTime;
    QString clockOutTime;
    QString status; // 正常 / 迟到 / 请假 / 缺勤
};

// 4. 待办审批记录（对应 4 个审批 Tab 表）
struct ApprovalRecord {
    int id = 0;
    QString applyType;   // "register" / "leave" / "resign" / "advance"
    QString empNo;
    QString name;
    QString payloadJson;
    QByteArray faceImage;
    QString status;      // "pending" / "approved" / "rejected"
    QString createdAt;
};

class DatabaseManager : public QObject
{
    Q_OBJECT
public:
    explicit DatabaseManager(QObject *parent = nullptr);
    ~DatabaseManager() override;
    // 禁止拷贝
    DatabaseManager(const DatabaseManager &) = delete;
    DatabaseManager &operator=(const DatabaseManager &) = delete;

    bool open(const QString &dbPath);

    void close();
    bool isOpen() const;
    QString lastError() const;

    // --- 广播日志 ---
    bool addBroadcastLog(const QString &content, int sentCount);
    QVector<BroadcastRecord> listBroadcastLogs(int limit = 50);

    // --- 员工与特征库 ---
    bool addEmployee(const EmployeeRecord &emp);
    bool deactivateEmployee(const QString &empNo);
    int activeEmployeeCount();
    QVector<EmployeeRecord> loadActiveEmployees();

    // --- 每日考勤 ---
    QVector<DailyAttendanceRow> listDailyAttendance(const QDate &date);
    bool recordClockIn(const QString &empNo, const QDate &date,
                       const QString &timeStr, const QString &status, double similarity);
    bool recordClockOut(const QString &empNo, const QDate &date,
                        const QString &timeStr, double similarity);
    bool recordLeave(const QString &empNo, const QDate &startDate, const QDate &endDate);
    // --- 待办审批 ---
    int insertApproval(const ApprovalRecord &rec);
    QVector<ApprovalRecord> listPendingApprovals(const QString &applyType);
    bool updateApprovalStatus(int id, const QString &status);

    QString nextEmpNo();


signals:


private:
    bool initTables();

    QSqlDatabase m_database;
    QString m_connectionName = QStringLiteral("facegate_conn");
    QString m_lastError;
};

#endif // DATABASE_MANAGER_H
