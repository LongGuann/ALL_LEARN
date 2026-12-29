/**
 * @file database_manager.cpp
 * @brief DatabaseManager 的具体实现：SQLite 参数调优、建表脚本解析与四大业务表 SQL 操作。
 *
 * 【关键实现细节】
 * 1. SQLite 运行时 PRAGMA：
 *    - `PRAGMA foreign_keys = ON`：SQLite 默认关闭外键校验，必须在每次打开连接时显式开启；
 *    - `PRAGMA journal_mode = WAL`：启用预写日志模式，提升读写并发能力与异常掉电安全性；
 *    - `PRAGMA busy_timeout = 5000`：发生瞬时锁冲突时等待最多 5 秒，减少 SQLITE_BUSY 报错。
 * 2. 建表脚本加载器：Qt 的 QSqlQuery::exec() 一次只能执行单条 SQL 语句，因此需要先剥离
 *    `--` 行注释（同时保护单引号字符串内的 `--`），再按 `;` 拆分逐条执行。
 * 3. Qt 连接安全关闭：调用 QSqlDatabase::removeDatabase() 前必须确保局部 QSqlDatabase
 *    对象已离开作用域析构，否则 Qt 会打印 "connection is still in use" 警告。
 */

#include "db/database_manager.h"

#include "common/app_config.h"

#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QSqlError>
#include <QSqlQuery>
#include <QVariant>

namespace {

/**
 * @brief 剥离 SQL 脚本文本中的单行注释（`-- ...`），便于按分号安全拆分多条语句。
 * @param sql 原始 SQL 脚本内容。
 * @return 去除行注释后的 SQL 文本。
 * @note 内部维护 `inSingleQuote` 状态机，避免误删单引号字符串字面量中出现的 `--`。
 */
QString stripSqlLineComments(const QString &sql)
{
    QString cleaned;
    cleaned.reserve(sql.size());

    const QStringList lines = sql.split(QLatin1Char('\n'));
    for (const QString &line : lines) {
        bool inSingleQuote = false;
        int commentPos = -1;
        for (int i = 0; i < line.size(); ++i) {
            const QChar ch = line.at(i);
            if (ch == QLatin1Char('\'')) {
                inSingleQuote = !inSingleQuote;
            } else if (!inSingleQuote && ch == QLatin1Char('-') && i + 1 < line.size() && line.at(i + 1) == QLatin1Char('-')) {
                commentPos = i;
                break;
            }
        }
        cleaned.append(commentPos >= 0 ? line.left(commentPos) : line);
        cleaned.append(QLatin1Char('\n'));
    }
    return cleaned;
}

/**
 * @brief 生成统一格式的当前本地时间戳字符串（"yyyy-MM-dd HH:mm:ss"）。
 * @return 格式化后的时间戳，供入库 created_at / reviewed_at 字段复用。
 */
QString currentTimestampStr()
{
    return QDateTime::currentDateTime().toString(QStringLiteral("yyyy-MM-dd HH:mm:ss"));
}

} // namespace

DatabaseManager::~DatabaseManager()
{
    close();
}

QSqlDatabase DatabaseManager::database() const
{
    // 第二参数传 false：仅获取现有连接句柄，绝不在连接已关闭时触发隐式 reopen
    return QSqlDatabase::database(m_connectionName, false);
}

bool DatabaseManager::open(const QString &dbPath,
                           const QString &schemaSqlPath,
                           QString *errorMsg)
{
    // 若此前已打开连接，先干净释放再重新打开
    close();

    // 1. 确保数据库文件所在的父目录存在（首次启动时 data/ 目录可能尚未创建）
    const QFileInfo dbInfo(dbPath);
    QDir parentDir = dbInfo.dir();
    if (!parentDir.exists() && !parentDir.mkpath(QStringLiteral("."))) {
        if (errorMsg) {
            *errorMsg = QStringLiteral("无法创建数据库目录：%1").arg(parentDir.absolutePath());
        }
        return false;
    }

    // 2. 基于对象地址生成唯一连接名，避免多实例或测试场景与默认连接名冲突
    m_connectionName = QStringLiteral("attendance_server_db_%1").arg(reinterpret_cast<quintptr>(this));
    if (QSqlDatabase::contains(m_connectionName)) {
        QSqlDatabase::removeDatabase(m_connectionName);
    }

    // 3. 注册并打开 QSQLITE 驱动连接
    QSqlDatabase db = QSqlDatabase::addDatabase(QStringLiteral("QSQLITE"), m_connectionName);
    db.setDatabaseName(dbPath);

    if (!db.open()) {
        if (errorMsg) {
            *errorMsg = QStringLiteral("打开 SQLite 数据库失败：%1").arg(db.lastError().text());
        }
        close();
        return false;
    }

    // 4. 配置 SQLite 关键 PRAGMA（使用独立作用域确保 QSqlQuery 在潜在 close() 前析构）
    {
        QSqlQuery pragmaQuery(db);
        // 开启外键约束，确保 attendance_records.emp_id 严格引用 employees.emp_id
        if (!pragmaQuery.exec(QStringLiteral("PRAGMA foreign_keys = ON;"))) {
            if (errorMsg) {
                *errorMsg = QStringLiteral("开启外键约束失败：%1").arg(pragmaQuery.lastError().text());
            }
            close();
            return false;
        }
        // 开启 WAL（Write-Ahead Logging）模式并设置 5 秒锁等待超时，提高并发与稳定性
        pragmaQuery.exec(QStringLiteral("PRAGMA journal_mode = WAL;"));
        pragmaQuery.exec(QStringLiteral("PRAGMA busy_timeout = 5000;"));
    }

    m_isOpen = true;

    // 5. 执行建表与索引脚本（使用 IF NOT EXISTS 保证幂等，重复启动不会覆盖已有数据）
    if (!schemaSqlPath.isEmpty()) {
        if (!executeSchemaFile(schemaSqlPath, errorMsg)) {
            close();
            return false;
        }
    }

    return true;
}

void DatabaseManager::close()
{
    if (!m_connectionName.isEmpty()) {
        // 必须用局部块限制 db 的生命周期：只有当 db 析构后，removeDatabase() 才不会报占用警告
        {
            QSqlDatabase db = QSqlDatabase::database(m_connectionName, false);
            if (db.isValid() && db.isOpen()) {
                db.close();
            }
        }
        QSqlDatabase::removeDatabase(m_connectionName);
        m_connectionName.clear();
    }
    m_isOpen = false;
}

bool DatabaseManager::isOpen() const
{
    return m_isOpen && database().isOpen();
}

bool DatabaseManager::executeSchemaFile(const QString &schemaSqlPath, QString *errorMsg)
{
    QFile file(schemaSqlPath);
    if (!file.open(QIODevice::ReadOnly | QIODevice::Text)) {
        if (errorMsg) {
            *errorMsg = QStringLiteral("无法读取 SQL 建表脚本：%1").arg(schemaSqlPath);
        }
        return false;
    }

    const QString rawSql = QString::fromUtf8(file.readAll());
    file.close();

    // 先剥离 -- 行注释，再按分号切分为单条 DDL 语句逐一执行
    const QString cleanedSql = stripSqlLineComments(rawSql);
    const QStringList statements = cleanedSql.split(QLatin1Char(';'), Qt::SkipEmptyParts);

    QSqlDatabase db = database();
    QSqlQuery query(db);
    for (const QString &stmt : statements) {
        const QString trimmed = stmt.trimmed();
        if (trimmed.isEmpty()) {
            continue;
        }
        if (!query.exec(trimmed)) {
            if (errorMsg) {
                *errorMsg = QStringLiteral("执行建表 SQL 失败：%1\n语句：%2")
                                .arg(query.lastError().text(), trimmed);
            }
            return false;
        }
    }

    return true;
}

QString DatabaseManager::generateNextEmpId() const
{
    // 工号基数从 1000 开始，故首位入职员工分配为 E1001
    int maxNum = 1000;
    if (!isOpen()) {
        return QStringLiteral("E1001");
    }

    // 扫描现有所有 E<数字> 工号取最大值（比字符串 MAX 排序更准确，避免 E999 > E1000 的字典序问题）
    QSqlQuery query(database());
    if (query.exec(QStringLiteral("SELECT emp_id FROM employees"))) {
        while (query.next()) {
            const QString id = query.value(0).toString().trimmed();
            if (id.startsWith(QLatin1Char('E'), Qt::CaseInsensitive)) {
                bool ok = false;
                const int num = id.mid(1).toInt(&ok);
                if (ok && num > maxNum) {
                    maxNum = num;
                }
            }
        }
    }
    return QStringLiteral("E%1").arg(maxNum + 1);
}

bool DatabaseManager::insertEmployee(common::EmployeeRecord &emp, QString *errorMsg)
{
    if (!isOpen()) {
        if (errorMsg) *errorMsg = QStringLiteral("数据库未打开");
        return false;
    }

    // 自动补全未显式指定的工号、默认在职状态及建档时间，并回写到引用参数 emp 供调用方展示
    if (emp.empId.trimmed().isEmpty()) {
        emp.empId = generateNextEmpId();
    }
    if (emp.status.trimmed().isEmpty()) {
        emp.status = QStringLiteral("ACTIVE");
    }
    if (emp.createdAt.trimmed().isEmpty()) {
        emp.createdAt = currentTimestampStr();
    }

    // 使用命名占位符参数化写入，防止 SQL 注入并安全绑定 512 字节 face_embedding 为 SQLite BLOB
    QSqlQuery query(database());
    query.prepare(QStringLiteral(
        "INSERT INTO employees "
        "(emp_id, name, id_card, phone, address, face_img_path, face_embedding, status, created_at) "
        "VALUES (:emp_id, :name, :id_card, :phone, :address, :face_img_path, :face_embedding, :status, :created_at)"));
    query.bindValue(QStringLiteral(":emp_id"), emp.empId);
    query.bindValue(QStringLiteral(":name"), emp.name);
    query.bindValue(QStringLiteral(":id_card"), emp.idCard);
    query.bindValue(QStringLiteral(":phone"), emp.phone);
    query.bindValue(QStringLiteral(":address"), emp.address);
    query.bindValue(QStringLiteral(":face_img_path"), emp.faceImgPath);
    query.bindValue(QStringLiteral(":face_embedding"), emp.faceEmbedding);
    query.bindValue(QStringLiteral(":status"), emp.status);
    query.bindValue(QStringLiteral(":created_at"), emp.createdAt);

    if (!query.exec()) {
        if (errorMsg) {
            *errorMsg = QStringLiteral("写入员工档案失败：%1").arg(query.lastError().text());
        }
        return false;
    }
    return true;
}

QVector<common::EmployeeRecord> DatabaseManager::loadActiveEmployees() const
{
    QVector<common::EmployeeRecord> list;
    if (!isOpen()) {
        return list;
    }

    // 仅查询 ACTIVE 在职员工及其特征向量，供 TcpServer 刷新 1:N 内存特征库
    QSqlQuery query(database());
    query.prepare(QStringLiteral(
        "SELECT emp_id, name, id_card, phone, address, face_img_path, face_embedding, status, created_at "
        "FROM employees WHERE status = 'ACTIVE' ORDER BY emp_id ASC"));
    if (query.exec()) {
        while (query.next()) {
            common::EmployeeRecord rec;
            rec.empId = query.value(0).toString();
            rec.name = query.value(1).toString();
            rec.idCard = query.value(2).toString();
            rec.phone = query.value(3).toString();
            rec.address = query.value(4).toString();
            rec.faceImgPath = query.value(5).toString();
            rec.faceEmbedding = query.value(6).toByteArray();
            rec.status = query.value(7).toString();
            rec.createdAt = query.value(8).toString();
            list.push_back(std::move(rec));
        }
    }
    return list;
}

QVector<common::EmployeeRecord> DatabaseManager::loadAllEmployees() const
{
    QVector<common::EmployeeRecord> list;
    if (!isOpen()) {
        return list;
    }

    QSqlQuery query(database());
    query.prepare(QStringLiteral(
        "SELECT emp_id, name, id_card, phone, address, face_img_path, face_embedding, status, created_at "
        "FROM employees ORDER BY emp_id ASC"));
    if (query.exec()) {
        while (query.next()) {
            common::EmployeeRecord rec;
            rec.empId = query.value(0).toString();
            rec.name = query.value(1).toString();
            rec.idCard = query.value(2).toString();
            rec.phone = query.value(3).toString();
            rec.address = query.value(4).toString();
            rec.faceImgPath = query.value(5).toString();
            rec.faceEmbedding = query.value(6).toByteArray();
            rec.status = query.value(7).toString();
            rec.createdAt = query.value(8).toString();
            list.push_back(std::move(rec));
        }
    }
    return list;
}

bool DatabaseManager::getEmployee(const QString &empId, common::EmployeeRecord &outEmp) const
{
    if (!isOpen()) {
        return false;
    }

    QSqlQuery query(database());
    query.prepare(QStringLiteral(
        "SELECT emp_id, name, id_card, phone, address, face_img_path, face_embedding, status, created_at "
        "FROM employees WHERE emp_id = :emp_id"));
    query.bindValue(QStringLiteral(":emp_id"), empId);
    if (!query.exec() || !query.next()) {
        return false;
    }

    outEmp.empId = query.value(0).toString();
    outEmp.name = query.value(1).toString();
    outEmp.idCard = query.value(2).toString();
    outEmp.phone = query.value(3).toString();
    outEmp.address = query.value(4).toString();
    outEmp.faceImgPath = query.value(5).toString();
    outEmp.faceEmbedding = query.value(6).toByteArray();
    outEmp.status = query.value(7).toString();
    outEmp.createdAt = query.value(8).toString();
    return true;
}

bool DatabaseManager::setEmployeeStatus(const QString &empId, const QString &status, QString *errorMsg)
{
    if (!isOpen()) {
        if (errorMsg) *errorMsg = QStringLiteral("数据库未打开");
        return false;
    }

    QSqlQuery query(database());
    query.prepare(QStringLiteral("UPDATE employees SET status = :status WHERE emp_id = :emp_id"));
    query.bindValue(QStringLiteral(":status"), status);
    query.bindValue(QStringLiteral(":emp_id"), empId);
    if (!query.exec()) {
        if (errorMsg) {
            *errorMsg = QStringLiteral("更新员工状态失败：%1").arg(query.lastError().text());
        }
        return false;
    }
    // 校验影响行数，防止传入不存在的工号被静默视为成功
    if (query.numRowsAffected() <= 0) {
        if (errorMsg) {
            *errorMsg = QStringLiteral("未找到工号为 %1 的员工").arg(empId);
        }
        return false;
    }
    return true;
}

bool DatabaseManager::existsIdCard(const QString &idCard) const
{
    if (!isOpen()) {
        return false;
    }
    QSqlQuery query(database());
    query.prepare(QStringLiteral("SELECT 1 FROM employees WHERE id_card = :id_card LIMIT 1"));
    query.bindValue(QStringLiteral(":id_card"), idCard);
    return query.exec() && query.next();
}

bool DatabaseManager::existsEmployee(const QString &empId, bool activeOnly) const
{
    if (!isOpen()) {
        return false;
    }
    QSqlQuery query(database());
    if (activeOnly) {
        query.prepare(QStringLiteral("SELECT 1 FROM employees WHERE emp_id = :emp_id AND status = 'ACTIVE' LIMIT 1"));
    } else {
        query.prepare(QStringLiteral("SELECT 1 FROM employees WHERE emp_id = :emp_id LIMIT 1"));
    }
    query.bindValue(QStringLiteral(":emp_id"), empId);
    return query.exec() && query.next();
}

bool DatabaseManager::recordClockIn(const QString &empId,
                                    const QString &workDate,
                                    const QString &clockInTime,
                                    const QString &status,
                                    double similarity,
                                    QString *errorMsg)
{
    if (!isOpen()) {
        if (errorMsg) *errorMsg = QStringLiteral("数据库未打开");
        return false;
    }

    // 利用 UNIQUE(emp_id, work_date) 执行 SQLite UPSERT：
    // - 当日首次打卡：直接插入新行；
    // - 当日已有记录但尚未记上班时间（例如先打了下班卡或请假）：补填上班时间与状态；
    // - 当日已有上班时间：保留最早的 clock_in_time 与原始状态（防止重复打卡洗掉迟到记录），仅刷新相似度
    QSqlQuery query(database());
    query.prepare(QStringLiteral(
        "INSERT INTO attendance_records (emp_id, work_date, clock_in_time, status, similarity) "
        "VALUES (:emp_id, :work_date, :clock_in_time, :status, :similarity) "
        "ON CONFLICT(emp_id, work_date) DO UPDATE SET "
        "clock_in_time = CASE WHEN clock_in_time IS NULL OR clock_in_time = '' THEN excluded.clock_in_time ELSE clock_in_time END, "
        "status = CASE WHEN clock_in_time IS NULL OR clock_in_time = '' THEN excluded.status ELSE status END, "
        "similarity = excluded.similarity"));
    query.bindValue(QStringLiteral(":emp_id"), empId);
    query.bindValue(QStringLiteral(":work_date"), workDate);
    query.bindValue(QStringLiteral(":clock_in_time"), clockInTime);
    query.bindValue(QStringLiteral(":status"), status);
    query.bindValue(QStringLiteral(":similarity"), similarity);

    if (!query.exec()) {
        if (errorMsg) {
            *errorMsg = QStringLiteral("写入上班打卡记录失败：%1").arg(query.lastError().text());
        }
        return false;
    }
    return true;
}

bool DatabaseManager::recordClockOut(const QString &empId,
                                     const QString &workDate,
                                     const QString &clockOutTime,
                                     const QString &status,
                                     double similarity,
                                     QString *errorMsg)
{
    if (!isOpen()) {
        if (errorMsg) *errorMsg = QStringLiteral("数据库未打开");
        return false;
    }

    // 1. 先查询当日是否已有考勤行，以便依据既定规则合并上下班考勤状态
    QSqlDatabase db = database();
    QSqlQuery checkQuery(db);
    checkQuery.prepare(QStringLiteral(
        "SELECT status FROM attendance_records WHERE emp_id = :emp_id AND work_date = :work_date"));
    checkQuery.bindValue(QStringLiteral(":emp_id"), empId);
    checkQuery.bindValue(QStringLiteral(":work_date"), workDate);

    QString finalStatus = status;
    bool exists = false;
    if (checkQuery.exec() && checkQuery.next()) {
        exists = true;
        const QString existingStatus = checkQuery.value(0).toString();
        if (status == QStringLiteral("EARLY_LEAVE")) {
            // 若上班已迟到则保留 LATE，其余标记为 EARLY_LEAVE
            finalStatus = (existingStatus == QStringLiteral("LATE")) ? existingStatus : status;
        } else if (status == QStringLiteral("NORMAL")) {
            // 若此前早退后又正常下班打卡，则恢复 NORMAL；若此前迟到/请假则保留
            if (existingStatus == QStringLiteral("LATE") || existingStatus == QStringLiteral("LEAVE")) {
                finalStatus = existingStatus;
            } else {
                finalStatus = QStringLiteral("NORMAL");
            }
        }
    }

    // 2. 根据是否已有当日记录分别执行 INSERT 或 UPDATE（允许员工多次下班打卡以最后一次为准）
    QSqlQuery query(db);
    if (!exists) {
        query.prepare(QStringLiteral(
            "INSERT INTO attendance_records (emp_id, work_date, clock_out_time, status, similarity) "
            "VALUES (:emp_id, :work_date, :clock_out_time, :status, :similarity)"));
    } else {
        query.prepare(QStringLiteral(
            "UPDATE attendance_records "
            "SET clock_out_time = :clock_out_time, status = :status, similarity = :similarity "
            "WHERE emp_id = :emp_id AND work_date = :work_date"));
    }

    query.bindValue(QStringLiteral(":emp_id"), empId);
    query.bindValue(QStringLiteral(":work_date"), workDate);
    query.bindValue(QStringLiteral(":clock_out_time"), clockOutTime);
    query.bindValue(QStringLiteral(":status"), finalStatus);
    query.bindValue(QStringLiteral(":similarity"), similarity);

    if (!query.exec()) {
        if (errorMsg) {
            *errorMsg = QStringLiteral("写入下班打卡记录失败：%1").arg(query.lastError().text());
        }
        return false;
    }
    return true;
}

bool DatabaseManager::markLeaveDateRange(const QString &empId,
                                         const QDate &startDate,
                                         const QDate &endDate,
                                         QString *errorMsg)
{
    if (!isOpen()) {
        if (errorMsg) *errorMsg = QStringLiteral("数据库未打开");
        return false;
    }
    if (!startDate.isValid() || !endDate.isValid() || endDate < startDate) {
        if (errorMsg) *errorMsg = QStringLiteral("无效的请假日期范围");
        return false;
    }

    // 开启显式事务：一方面保证多日请假“全成功或全回滚”的原子性，另一方面显著减少逐天刷盘开销
    QSqlDatabase db = database();
    if (!db.transaction()) {
        if (errorMsg) {
            *errorMsg = QStringLiteral("开启数据库事务失败：%1").arg(db.lastError().text());
        }
        return false;
    }

    QSqlQuery query(db);
    query.prepare(QStringLiteral(
        "INSERT INTO attendance_records (emp_id, work_date, status, similarity) "
        "VALUES (:emp_id, :work_date, 'LEAVE', 0.0) "
        "ON CONFLICT(emp_id, work_date) DO UPDATE SET status = 'LEAVE'"));

    // 遍历闭区间 [startDate, endDate] 逐日写入 LEAVE 状态
    for (QDate d = startDate; d <= endDate; d = d.addDays(1)) {
        query.bindValue(QStringLiteral(":emp_id"), empId);
        query.bindValue(QStringLiteral(":work_date"), d.toString(QStringLiteral("yyyy-MM-dd")));
        if (!query.exec()) {
            const QString err = query.lastError().text();
            db.rollback();
            if (errorMsg) {
                *errorMsg = QStringLiteral("写入请假考勤失败：%1").arg(err);
            }
            return false;
        }
    }

    if (!db.commit()) {
        if (errorMsg) {
            *errorMsg = QStringLiteral("提交请假事务失败：%1").arg(db.lastError().text());
        }
        return false;
    }
    return true;
}

QVector<common::AttendanceRecord> DatabaseManager::queryDailyEmployeeAttendance(const QDate &date) const
{
    QVector<common::AttendanceRecord> list;
    if (!isOpen() || !date.isValid()) {
        return list;
    }

    // 以 employees 为左表 LEFT JOIN 当日 attendance_records：
    // 1. 保证所有已建档员工都会展示在当日明细表中，未打卡的在职员工自动识别为缺勤（ABSENT）；
    // 2. 用 length(e.face_embedding) 代替直接读取 512B BLOB，降低界面刷新时的内存与拷贝开销
    const QString dateStr = date.toString(QStringLiteral("yyyy-MM-dd"));
    QSqlQuery query(database());
    query.prepare(QStringLiteral(
        "SELECT e.emp_id, e.name, e.id_card, e.phone, e.address, "
        "       length(e.face_embedding), e.status, "
        "       a.id, a.clock_in_time, a.clock_out_time, a.status, a.similarity "
        "FROM employees e "
        "LEFT JOIN attendance_records a "
        "       ON e.emp_id = a.emp_id AND a.work_date = :work_date "
        "ORDER BY e.emp_id ASC"));
    query.bindValue(QStringLiteral(":work_date"), dateStr);

    if (query.exec()) {
        while (query.next()) {
            common::AttendanceRecord rec;
            rec.empId = query.value(0).toString();
            rec.empName = query.value(1).toString();
            rec.idCard = query.value(2).toString();
            rec.phone = query.value(3).toString();
            rec.address = query.value(4).toString();
            rec.hasEmbedding = (query.value(5).toInt() == common::kFaceFeatureBytes);
            rec.empStatus = query.value(6).toString();
            rec.workDate = dateStr;

            // a.id 非 NULL 说明当日存在考勤记录；否则根据员工是否已离职派生 RESIGNED 或 ABSENT
            const bool hasAttendance = !query.value(7).isNull();
            if (hasAttendance) {
                rec.id = query.value(7).toLongLong();
                rec.clockInTime = query.value(8).toString();
                rec.clockOutTime = query.value(9).toString();
                rec.status = query.value(10).toString();
                rec.similarity = query.value(11).toDouble();
            } else if (rec.empStatus == QStringLiteral("RESIGNED")) {
                rec.status = QStringLiteral("RESIGNED");
            } else {
                rec.status = QStringLiteral("ABSENT");
            }

            list.push_back(std::move(rec));
        }
    }
    return list;
}

qint64 DatabaseManager::insertApprovalRequest(const common::ApprovalRequest &req, QString *errorMsg)
{
    if (!isOpen()) {
        if (errorMsg) *errorMsg = QStringLiteral("数据库未打开");
        return -1;
    }

    const QString createdAt = req.createdAt.trimmed().isEmpty() ? currentTimestampStr() : req.createdAt;
    const QString reviewStatus = req.reviewStatus.trimmed().isEmpty() ? QStringLiteral("PENDING") : req.reviewStatus;

    QSqlQuery query(database());
    query.prepare(QStringLiteral(
        "INSERT INTO approval_requests "
        "(req_type, emp_id, applicant_name, payload_json, face_img_path, review_status, review_note, created_at) "
        "VALUES (:req_type, :emp_id, :applicant_name, :payload_json, :face_img_path, :review_status, :review_note, :created_at)"));
    query.bindValue(QStringLiteral(":req_type"), req.reqType);
    // 可选文本字段为空时显式绑定类型化空 QVariant（写入 SQL NULL），比空串更符合表结构语义
    query.bindValue(QStringLiteral(":emp_id"), req.empId.isEmpty() ? QVariant(QMetaType(QMetaType::QString)) : QVariant(req.empId));
    query.bindValue(QStringLiteral(":applicant_name"), req.applicantName);
    query.bindValue(QStringLiteral(":payload_json"), req.payloadJson);
    query.bindValue(QStringLiteral(":face_img_path"), req.faceImgPath.isEmpty() ? QVariant(QMetaType(QMetaType::QString)) : QVariant(req.faceImgPath));
    query.bindValue(QStringLiteral(":review_status"), reviewStatus);
    query.bindValue(QStringLiteral(":review_note"), req.reviewNote.isEmpty() ? QVariant(QMetaType(QMetaType::QString)) : QVariant(req.reviewNote));
    query.bindValue(QStringLiteral(":created_at"), createdAt);

    if (!query.exec()) {
        if (errorMsg) {
            *errorMsg = QStringLiteral("写入审批申请失败：%1").arg(query.lastError().text());
        }
        return -1;
    }
    return query.lastInsertId().toLongLong();
}

QVector<common::ApprovalRequest> DatabaseManager::loadPendingApprovals(const QString &reqType) const
{
    QVector<common::ApprovalRequest> list;
    if (!isOpen()) {
        return list;
    }

    // 支持按审批类型分 Tab 查询或一次性拉取全部待办，按 id 升序保持先提交先审批
    QSqlQuery query(database());
    if (reqType.isEmpty()) {
        query.prepare(QStringLiteral(
            "SELECT id, req_type, emp_id, applicant_name, payload_json, face_img_path, "
            "       review_status, review_note, created_at, reviewed_at "
            "FROM approval_requests WHERE review_status = 'PENDING' ORDER BY id ASC"));
    } else {
        query.prepare(QStringLiteral(
            "SELECT id, req_type, emp_id, applicant_name, payload_json, face_img_path, "
            "       review_status, review_note, created_at, reviewed_at "
            "FROM approval_requests WHERE review_status = 'PENDING' AND req_type = :req_type ORDER BY id ASC"));
        query.bindValue(QStringLiteral(":req_type"), reqType);
    }

    if (query.exec()) {
        while (query.next()) {
            common::ApprovalRequest rec;
            rec.id = query.value(0).toLongLong();
            rec.reqType = query.value(1).toString();
            rec.empId = query.value(2).toString();
            rec.applicantName = query.value(3).toString();
            rec.payloadJson = query.value(4).toString();
            rec.faceImgPath = query.value(5).toString();
            rec.reviewStatus = query.value(6).toString();
            rec.reviewNote = query.value(7).toString();
            rec.createdAt = query.value(8).toString();
            rec.reviewedAt = query.value(9).toString();
            list.push_back(std::move(rec));
        }
    }
    return list;
}

bool DatabaseManager::getApprovalRequest(qint64 id, common::ApprovalRequest &outReq) const
{
    if (!isOpen()) {
        return false;
    }

    QSqlQuery query(database());
    query.prepare(QStringLiteral(
        "SELECT id, req_type, emp_id, applicant_name, payload_json, face_img_path, "
        "       review_status, review_note, created_at, reviewed_at "
        "FROM approval_requests WHERE id = :id"));
    query.bindValue(QStringLiteral(":id"), id);
    if (!query.exec() || !query.next()) {
        return false;
    }

    outReq.id = query.value(0).toLongLong();
    outReq.reqType = query.value(1).toString();
    outReq.empId = query.value(2).toString();
    outReq.applicantName = query.value(3).toString();
    outReq.payloadJson = query.value(4).toString();
    outReq.faceImgPath = query.value(5).toString();
    outReq.reviewStatus = query.value(6).toString();
    outReq.reviewNote = query.value(7).toString();
    outReq.createdAt = query.value(8).toString();
    outReq.reviewedAt = query.value(9).toString();
    return true;
}

bool DatabaseManager::updateApprovalStatus(qint64 id,
                                           const QString &reviewStatus,
                                           const QString &reviewNote,
                                           QString *errorMsg)
{
    if (!isOpen()) {
        if (errorMsg) *errorMsg = QStringLiteral("数据库未打开");
        return false;
    }

    // 同步写入管理员审批结论、备注以及服务端当前审核时间戳
    QSqlQuery query(database());
    query.prepare(QStringLiteral(
        "UPDATE approval_requests "
        "SET review_status = :review_status, review_note = :review_note, reviewed_at = :reviewed_at "
        "WHERE id = :id"));
    query.bindValue(QStringLiteral(":review_status"), reviewStatus);
    query.bindValue(QStringLiteral(":review_note"), reviewNote);
    query.bindValue(QStringLiteral(":reviewed_at"), currentTimestampStr());
    query.bindValue(QStringLiteral(":id"), id);

    if (!query.exec()) {
        if (errorMsg) {
            *errorMsg = QStringLiteral("更新审批状态失败：%1").arg(query.lastError().text());
        }
        return false;
    }
    return query.numRowsAffected() > 0;
}

qint64 DatabaseManager::insertBroadcast(const QString &content,
                                        const QString &createdAt,
                                        QString *errorMsg)
{
    if (!isOpen()) {
        if (errorMsg) *errorMsg = QStringLiteral("数据库未打开");
        return -1;
    }

    const QString ts = createdAt.trimmed().isEmpty() ? currentTimestampStr() : createdAt;

    QSqlQuery query(database());
    query.prepare(QStringLiteral(
        "INSERT INTO broadcast_logs (content, created_at) VALUES (:content, :created_at)"));
    query.bindValue(QStringLiteral(":content"), content);
    query.bindValue(QStringLiteral(":created_at"), ts);

    if (!query.exec()) {
        if (errorMsg) {
            *errorMsg = QStringLiteral("保存广播历史失败：%1").arg(query.lastError().text());
        }
        return -1;
    }
    return query.lastInsertId().toLongLong();
}

QVector<common::BroadcastLog> DatabaseManager::loadRecentBroadcasts(int limit) const
{
    QVector<common::BroadcastLog> list;
    if (!isOpen()) {
        return list;
    }

    // 按 id 倒序取最新 limit 条广播历史，用于服务端启动时恢复历史通知列表
    QSqlQuery query(database());
    query.prepare(QStringLiteral(
        "SELECT id, content, created_at FROM broadcast_logs ORDER BY id DESC LIMIT :limit"));
    query.bindValue(QStringLiteral(":limit"), limit);

    if (query.exec()) {
        while (query.next()) {
            common::BroadcastLog log;
            log.id = query.value(0).toLongLong();
            log.content = query.value(1).toString();
            log.createdAt = query.value(2).toString();
            list.push_back(std::move(log));
        }
    }
    return list;
}
