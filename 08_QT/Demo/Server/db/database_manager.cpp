#include "database_manager.h"

#include <QSqlDatabase>
#include <QSqlQuery>
#include <QSqlError>
#include <QDir>
#include <QFileInfo>

DatabaseManager::DatabaseManager(QObject *parent) : QObject { parent }

{

}

DatabaseManager::~DatabaseManager()
{
    close();
}


bool DatabaseManager::open(const QString &dbPath)
{
    close();
    // 确保数据库文件所在的父目录存在（SQLite 不会自动创建不存在的目录）
    const QString dirPath = QFileInfo(dbPath).absolutePath();
    if (!QDir().mkpath(dirPath)) {
        m_lastError = QStringLiteral("无法创建数据库目录: %1").arg(dirPath);
        return false;
    }

    // 获取或创建命名连接（防止重复 addDatabase 报警告）
    if (QSqlDatabase::contains(m_connectionName)) {
        m_database = QSqlDatabase::database(m_connectionName);
    } else {
        m_database = QSqlDatabase::addDatabase(QStringLiteral("QSQLITE"), m_connectionName);
    }
    m_database.setDatabaseName(dbPath);

    // 打开数据库文件
    if (!m_database.open()) {
        m_lastError = m_database.lastError().text();
        return false;
    }

    // 开启 SQLite 外键约束 & WAL 模式，再执行建表
    return initTables();
}

void DatabaseManager::close()
{
    if (m_database.isValid()) {
        if (m_database.isOpen()) {
            m_database.close();
        }
        m_database = QSqlDatabase(); // 必须先释放对象，再 removeDatabase
        QSqlDatabase::removeDatabase(m_connectionName);
    }
}

bool DatabaseManager::isOpen() const
{
    return m_database.isValid() && m_database.isOpen();
}

QString DatabaseManager::lastError() const
{
    return m_lastError;
}

bool DatabaseManager::initTables()
{
    // 把所有初始化 SQL 集中放进列表，顺序执行（用 R"(...)" 写多行 SQL 最清晰）
    const QStringList statements = {
        QStringLiteral("PRAGMA foreign_keys = ON;"),
        QStringLiteral("PRAGMA journal_mode = WAL;"),

        // 1. 员工档案与 128D 人脸特征表
        QStringLiteral(R"(
            CREATE TABLE IF NOT EXISTS employees (
                id           INTEGER PRIMARY KEY AUTOINCREMENT,
                emp_no       TEXT    NOT NULL UNIQUE,
                name         TEXT    NOT NULL,
                id_card      TEXT    DEFAULT '',
                phone        TEXT    DEFAULT '',
                address      TEXT    DEFAULT '',
                face_feature BLOB,
                is_active    INTEGER NOT NULL DEFAULT 1,
                created_at   TEXT    NOT NULL DEFAULT (datetime('now', 'localtime'))
            );
        )"),

        // 2. 每日考勤记录表（同一员工同一天仅一条，方便先写上班再更新下班）
        QStringLiteral(R"(
            CREATE TABLE IF NOT EXISTS attendance_records (
                id             INTEGER PRIMARY KEY AUTOINCREMENT,
                emp_no         TEXT NOT NULL,
                work_date      TEXT NOT NULL,
                clock_in_time  TEXT DEFAULT '',
                clock_out_time TEXT DEFAULT '',
                status         TEXT NOT NULL DEFAULT '缺勤',
                similarity     REAL NOT NULL DEFAULT 0.0,
                UNIQUE(emp_no, work_date),
                FOREIGN KEY (emp_no) REFERENCES employees(emp_no) ON DELETE CASCADE
            );
        )"),

        // 3. 待办审批队列（入职/请假/离职/出差备用金 4 类共用）
        QStringLiteral(R"(
            CREATE TABLE IF NOT EXISTS approvals (
                id           INTEGER PRIMARY KEY AUTOINCREMENT,
                apply_type   TEXT NOT NULL,
                emp_no       TEXT DEFAULT '',
                name         TEXT NOT NULL,
                payload_json TEXT NOT NULL DEFAULT '{}',
                face_image   BLOB,
                status       TEXT NOT NULL DEFAULT 'pending',
                created_at   TEXT NOT NULL DEFAULT (datetime('now', 'localtime'))
            );
        )"),

        // 4. 全员广播历史表
        QStringLiteral(R"(
            CREATE TABLE IF NOT EXISTS broadcast_logs (
                id         INTEGER PRIMARY KEY AUTOINCREMENT,
                content    TEXT    NOT NULL,
                sent_count INTEGER NOT NULL DEFAULT 0,
                created_at TEXT    NOT NULL DEFAULT (datetime('now', 'localtime'))
            );
        )")
    };

    QSqlQuery query(m_database); // 关键：必须传入 m_database！
    for (const QString &sql : statements) {
        if (!query.exec(sql)) {
            m_lastError = query.lastError().text();
            return false;
        }
    }
    return true;
}

//// 插入 / 更新
// 广播日志
bool DatabaseManager::addBroadcastLog(const QString &content, int sentCount)
{
    QSqlQuery query(m_database);
    query.prepare(QStringLiteral(
        "INSERT INTO broadcast_logs (content, sent_count) VALUES (:content, :sent_count)"));
    query.bindValue(":content", content);
    query.bindValue(":sent_count", sentCount);

    if (!query.exec()) {
        m_lastError = query.lastError().text();
        return false;
    }
    return true;
}
// 添加员工
bool DatabaseManager::addEmployee(const EmployeeRecord &emp)
{
    QSqlQuery query(m_database);
    query.prepare(QStringLiteral(R"(
        INSERT INTO employees (emp_no, name, id_card, phone, address, face_feature, is_active)
        VALUES (:emp_no, :name, :id_card, :phone, :address, :face_feature, 1)
    )"));
    query.bindValue(":emp_no", emp.empNo);
    query.bindValue(":name", emp.name);
    query.bindValue(":id_card", emp.idCard);
    query.bindValue(":phone", emp.phone);
    query.bindValue(":address", emp.address);
    query.bindValue(":face_feature", emp.faceFeature); // BLOB 直接绑 QByteArray

    if (!query.exec()) {
        m_lastError = query.lastError().text();
        return false;
    }
    return true;
}

// 员工离职（逻辑停用）
bool DatabaseManager::deactivateEmployee(const QString &empNo)
{
    QSqlQuery query(m_database);
    query.prepare(QStringLiteral(
        "UPDATE employees SET is_active = 0 WHERE emp_no = :emp_no"));
    query.bindValue(":emp_no", empNo);

    if (!query.exec()) {
        m_lastError = query.lastError().text();
        return false;
    }
    if (query.numRowsAffected() == 0) {
        m_lastError = QStringLiteral("未找到对应工号: %1").arg(empNo);
        return false;
    }
    return true;
}

//// 查询列表
/// 广播历史
QVector<BroadcastRecord> DatabaseManager::listBroadcastLogs(int limit)
{
    QVector<BroadcastRecord> list;
    QSqlQuery query(m_database);
    query.prepare(QStringLiteral(
        "SELECT id, content, sent_count, created_at "
        "FROM broadcast_logs ORDER BY id DESC LIMIT :limit"));
    query.bindValue(":limit", limit);

    if (!query.exec()) {
        m_lastError = query.lastError().text();
        return list;
    }

    while (query.next()) {
        BroadcastRecord r;
        r.id = query.value(0).toInt();
        r.content = query.value(1).toString();
        r.sentCount = query.value(2).toInt();
        r.createdAt = query.value(3).toString();
        list.append(r);
    }
    return list;
}

int DatabaseManager::activeEmployeeCount()
{
    QSqlQuery query(m_database);
    if (query.exec(QStringLiteral("SELECT COUNT(*) FROM employees WHERE is_active = 1"))
        && query.next()) {
        return query.value(0).toInt();
    }
    return 0;
}

// 加载所有在职员工（供人脸识别特征底库使用）
QVector<EmployeeRecord> DatabaseManager::loadActiveEmployees()
{
    QVector<EmployeeRecord> list;
    QSqlQuery query(m_database);
    if (!query.exec(QStringLiteral(
            "SELECT emp_no, name, id_card, phone, address, face_feature, is_active "
            "FROM employees WHERE is_active = 1 ORDER BY emp_no ASC"))) {
        m_lastError = query.lastError().text();
        return list;
    }

    while (query.next()) {
        EmployeeRecord emp;
        emp.empNo       = query.value(0).toString();
        emp.name        = query.value(1).toString();
        emp.idCard      = query.value(2).toString();
        emp.phone       = query.value(3).toString();
        emp.address     = query.value(4).toString();
        emp.faceFeature = query.value(5).toByteArray();
        emp.isActive    = query.value(6).toInt() == 1;
        list.append(emp);
    }
    return list;
}

/// 当日考勤
// 关键 SQL：用 LEFT JOIN 把在职员工和指定日期考勤拼在一起，没打卡的自动算“缺勤”
QVector<DailyAttendanceRow> DatabaseManager::listDailyAttendance(const QDate &date)
{
    QVector<DailyAttendanceRow> rows;
    QSqlQuery query(m_database);
    query.prepare(QStringLiteral(R"(
        SELECT e.emp_no, e.name, e.id_card, e.phone, e.address,
               CASE WHEN e.face_feature IS NOT NULL AND length(e.face_feature) > 0 THEN 1 ELSE 0 END,
               COALESCE(a.clock_in_time, ''),
               COALESCE(a.clock_out_time, ''),
               COALESCE(a.status, '缺勤')
        FROM employees e
        LEFT JOIN attendance_records a
               ON e.emp_no = a.emp_no AND a.work_date = :work_date
        WHERE e.is_active = 1
        ORDER BY e.emp_no ASC
    )"));
    query.bindValue(":work_date", date.toString(QStringLiteral("yyyy-MM-dd")));

    if (!query.exec()) {
        m_lastError = query.lastError().text();
        return rows;
    }

    while (query.next()) {
        DailyAttendanceRow r;
        r.empNo        = query.value(0).toString();
        r.name         = query.value(1).toString();
        r.idCard       = query.value(2).toString();
        r.phone        = query.value(3).toString();
        r.address      = query.value(4).toString();
        r.hasFeature   = query.value(5).toInt() == 1;
        r.clockInTime  = query.value(6).toString();
        r.clockOutTime = query.value(7).toString();
        r.status       = query.value(8).toString();
        rows.append(r);
    }
    return rows;
}

//// 打卡, 某一天内同一员工存在打卡记录就更新, 不存在就插入记录
bool DatabaseManager::recordClockIn(const QString &empNo, const QDate &date,
                                    const QString &timeStr, const QString &status,
                                    double similarity)
{
    QSqlQuery query(m_database);
    query.prepare(QStringLiteral(R"(
        INSERT INTO attendance_records (emp_no, work_date, clock_in_time, status, similarity)
        VALUES (:emp_no, :work_date, :clock_in, :status, :sim)
        ON CONFLICT(emp_no, work_date) DO UPDATE SET
            clock_in_time = CASE WHEN clock_in_time = '' THEN excluded.clock_in_time ELSE clock_in_time END,
            status = excluded.status,
            similarity = excluded.similarity
    )"));
    query.bindValue(":emp_no", empNo);
    query.bindValue(":work_date", date.toString(QStringLiteral("yyyy-MM-dd")));
    query.bindValue(":clock_in", timeStr);
    query.bindValue(":status", status);
    query.bindValue(":sim", similarity);

    if (!query.exec()) {
        m_lastError = query.lastError().text();
        return false;
    }
    return true;
}

// 下班打卡（当天已有记录则更新下班时间，无记录则插入）
bool DatabaseManager::recordClockOut(const QString &empNo, const QDate &date,
                                     const QString &timeStr, double similarity)
{
    QSqlQuery query(m_database);
    query.prepare(QStringLiteral(R"(
        INSERT INTO attendance_records (emp_no, work_date, clock_out_time, status, similarity)
        VALUES (:emp_no, :work_date, :clock_out, '正常', :sim)
        ON CONFLICT(emp_no, work_date) DO UPDATE SET
            clock_out_time = excluded.clock_out_time,
            status = CASE WHEN status = '缺勤' THEN '正常' ELSE status END,
            similarity = excluded.similarity
    )"));
    query.bindValue(":emp_no", empNo);
    query.bindValue(":work_date", date.toString(QStringLiteral("yyyy-MM-dd")));
    query.bindValue(":clock_out", timeStr);
    query.bindValue(":sim", similarity);

    if (!query.exec()) {
        m_lastError = query.lastError().text();
        return false;
    }
    return true;
}

bool DatabaseManager::recordLeave(const QString &empNo, const QDate &startDate, const QDate &endDate)
{
    if (!startDate.isValid() || !endDate.isValid() || endDate < startDate) {
        m_lastError = QStringLiteral("请假起止日期无效");
        return false;
    }

    QSqlQuery query(m_database);
    query.prepare(QStringLiteral(R"(
        INSERT INTO attendance_records (emp_no, work_date, status)
        VALUES (:emp_no, :work_date, '请假')
        ON CONFLICT(emp_no, work_date) DO UPDATE SET status = '请假'
    )"));

    for (QDate d = startDate; d <= endDate; d = d.addDays(1)) {
        query.bindValue(":emp_no", empNo);
        query.bindValue(":work_date", d.toString(QStringLiteral("yyyy-MM-dd")));
        if (!query.exec()) {
            m_lastError = query.lastError().text();
            return false;
        }
    }
    return true;
}

//// 待办审批队列
// 新增审批申请（成功返回自增申请编号，失败返回 -1）
int DatabaseManager::insertApproval(const ApprovalRecord &rec)
{
    QSqlQuery query(m_database);
    query.prepare(QStringLiteral(R"(
        INSERT INTO approvals (apply_type, emp_no, name, payload_json, face_image, status)
        VALUES (:apply_type, :emp_no, :name, :payload_json, :face_image, :status)
    )"));
    query.bindValue(":apply_type", rec.applyType);
    query.bindValue(":emp_no", rec.empNo);
    query.bindValue(":name", rec.name);
    query.bindValue(":payload_json", rec.payloadJson.isEmpty() ? QStringLiteral("{}") : rec.payloadJson);
    query.bindValue(":face_image", rec.faceImage);
    query.bindValue(":status", rec.status.isEmpty() ? QStringLiteral("pending") : rec.status);

    if (!query.exec()) {
        m_lastError = query.lastError().text();
        return -1;
    }
    return query.lastInsertId().toInt();
}

// 查询某类待审批列表（register / leave / resign / advance）
QVector<ApprovalRecord> DatabaseManager::listPendingApprovals(const QString &applyType)
{
    QVector<ApprovalRecord> list;
    QSqlQuery query(m_database);
    query.prepare(QStringLiteral(R"(
        SELECT id, apply_type, emp_no, name, payload_json, face_image, status, created_at
        FROM approvals
        WHERE apply_type = :apply_type AND status = 'pending'
        ORDER BY id ASC
    )"));
    query.bindValue(":apply_type", applyType);

    if (!query.exec()) {
        m_lastError = query.lastError().text();
        return list;
    }

    while (query.next()) {
        ApprovalRecord r;
        r.id          = query.value(0).toInt();
        r.applyType   = query.value(1).toString();
        r.empNo       = query.value(2).toString();
        r.name        = query.value(3).toString();
        r.payloadJson = query.value(4).toString();
        r.faceImage   = query.value(5).toByteArray();
        r.status      = query.value(6).toString();
        r.createdAt   = query.value(7).toString();
        list.append(r);
    }
    return list;
}

// 更新审批状态（approved / rejected）
bool DatabaseManager::updateApprovalStatus(int id, const QString &status)
{
    QSqlQuery query(m_database);
    query.prepare(QStringLiteral(
        "UPDATE approvals SET status = :status WHERE id = :id"));
    query.bindValue(":status", status);
    query.bindValue(":id", id);

    if (!query.exec()) {
        m_lastError = query.lastError().text();
        return false;
    }
    if (query.numRowsAffected() == 0) {
        m_lastError = QStringLiteral("未找到编号为 %1 的审批记录").arg(id);
        return false;
    }
    return true;
}

QString DatabaseManager::nextEmpNo()
{
    QSqlQuery query(m_database);
    int nextId = 1;
    if (query.exec(QStringLiteral("SELECT COALESCE(MAX(id), 0) + 1 FROM employees"))
        && query.next()) {
        nextId = query.value(0).toInt();
    }
    return QStringLiteral("EN%1").arg(nextId, 4, 10, QChar('0'));
}
