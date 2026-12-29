/**
 * @file database_manager.h
 * @brief 服务端 SQLite 数据访问层（DatabaseManager）的接口声明。
 *
 * 【在 Server 架构中的角色】
 * 本模块是服务端唯一的持久化入口（DAO 层），向上为 ServerWindow（管理界面）与
 * TcpServer（网络业务分发器）屏蔽原始 SQL 细节，统一管理 4 张核心业务表：
 * 1. employees          ：员工档案与 512 字节 128D 人脸特征向量（BLOB）；
 * 2. attendance_records ：每日上下班打卡时间、考勤状态（正常/迟到/早退/请假）与相似度；
 * 3. approval_requests  ：客户端自助提交的四类审批单（入职/请假/离职/备用金）；
 * 4. broadcast_logs     ：管理员下发的全员广播通知历史。
 *
 * 【线程安全契约】
 * Qt 的 QSqlDatabase 连接严格绑定到创建并打开它的线程（本项目中为 GUI 主线程）。
 * 因此，DatabaseManager 的所有成员函数都必须在主线程调用；QThreadPool 中的异步推理任务
 * 禁止直接访问 DatabaseManager，必须通过 QMetaObject::invokeMethod 切回主线程后落库。
 */

#ifndef SERVER_DB_DATABASE_MANAGER_H
#define SERVER_DB_DATABASE_MANAGER_H

#include "common/types.h"

#include <QDate>
#include <QSqlDatabase>
#include <QString>
#include <QVector>

/**
 * @class DatabaseManager
 * @brief 封装 SQLite 数据库连接生命周期与业务表 CRUD 操作的管理器。
 */
class DatabaseManager
{
public:
    /// 默认构造：仅初始化未打开状态，需显式调用 open() 建立连接。
    DatabaseManager() = default;
    /// 析构函数：自动调用 close() 关闭连接并从 Qt 连接池注销，防止资源泄漏。
    ~DatabaseManager();

    /// 禁止拷贝：一个实例独占一个命名 QSqlDatabase 连接。
    DatabaseManager(const DatabaseManager &) = delete;
    DatabaseManager &operator=(const DatabaseManager &) = delete;

    /**
     * @brief 打开（或自动创建）SQLite 数据库，配置运行参数并可选执行建表脚本。
     * @param dbPath        SQLite 数据库文件路径（若父目录不存在将自动创建）。
     * @param schemaSqlPath 建表 DDL 脚本路径（为空则跳过建表）。
     * @param errorMsg      可选错误输出参数。
     * @return 打开与初始化全部成功返回 true；失败时自动清理连接并返回 false。
     */
    bool open(const QString &dbPath,
              const QString &schemaSqlPath,
              QString *errorMsg = nullptr);

    /**
     * @brief 安全关闭当前 SQLite 连接并从 Qt 全局连接注册表中移除。
     */
    void close();

    /**
     * @brief 查询数据库是否处于已打开且连接有效状态。
     * @return 可正常执行查询返回 true，否则返回 false。
     */
    bool isOpen() const;

    // =========================================================================
    // employees 表 CRUD：员工档案、在职状态与人脸特征库管理
    // =========================================================================

    /**
     * @brief 生成下一个自增员工工号（格式如 "E1001"、"E1002"...）。
     * @return 递增后的新工号字符串（空库或未打开时从 "E1001" 起步）。
     */
    QString generateNextEmpId() const;

    /**
     * @brief 插入一条新员工档案记录（含 512 字节人脸特征 BLOB）。
     * @param emp      输入输出参数：若 empId/status/createdAt 为空，将在入库前自动补全。
     * @param errorMsg 可选错误输出参数。
     * @return 插入成功返回 true，失败返回 false。
     */
    bool insertEmployee(common::EmployeeRecord &emp, QString *errorMsg = nullptr);

    /**
     * @brief 加载所有在职（status = 'ACTIVE'）员工列表（含人脸特征向量）。
     * @return 按 emp_id 升序排列的在职员工列表，供 TcpServer 构建 1:N 内存特征库。
     */
    QVector<common::EmployeeRecord> loadActiveEmployees() const;

    /**
     * @brief 加载全部员工列表（含在职与已离职）。
     * @return 按 emp_id 升序排列的全量员工记录。
     */
    QVector<common::EmployeeRecord> loadAllEmployees() const;

    /**
     * @brief 按工号精确查询单个员工的完整档案。
     * @param empId  目标员工工号。
     * @param outEmp 输出参数，查到时填充该员工记录。
     * @return 查到返回 true，未找到或数据库未打开返回 false。
     */
    bool getEmployee(const QString &empId, common::EmployeeRecord &outEmp) const;

    /**
     * @brief 修改员工在职状态（如审批离职时更新为 "RESIGNED"）。
     * @param empId    目标工号。
     * @param status   新状态字符串（"ACTIVE" / "RESIGNED"）。
     * @param errorMsg 可选错误输出参数。
     * @return 更新成功且影响行数 > 0 返回 true，否则返回 false。
     */
    bool setEmployeeStatus(const QString &empId, const QString &status, QString *errorMsg = nullptr);

    /**
     * @brief 检查指定身份证号是否已存在于员工表中（用于防止重复入职注册）。
     * @param idCard 18 位身份证号。
     * @return 已存在返回 true，否则返回 false。
     */
    bool existsIdCard(const QString &idCard) const;

    /**
     * @brief 检查指定工号是否存在（可选限定为仅在职员工）。
     * @param empId      目标工号。
     * @param activeOnly 为 true 时仅匹配 status = 'ACTIVE' 的在职员工。
     * @return 满足条件返回 true，否则返回 false。
     */
    bool existsEmployee(const QString &empId, bool activeOnly = false) const;

    // =========================================================================
    // attendance_records 表 CRUD：上下班打卡、请假落表与按日联表统计
    // =========================================================================

    /**
     * @brief 记录上班打卡（UPSERT 语义，保留当日首次上班打卡时间与状态）。
     * @param empId       员工工号。
     * @param workDate    考勤日期（"yyyy-MM-dd"）。
     * @param clockInTime 上班打卡时间（"HH:mm:ss"）。
     * @param status      本次判定状态（"NORMAL" 或 "LATE"）。
     * @param similarity  本次人脸比对余弦相似度。
     * @param errorMsg    可选错误输出参数。
     * @return 写入成功返回 true，否则返回 false。
     */
    bool recordClockIn(const QString &empId,
                       const QString &workDate,
                       const QString &clockInTime,
                       const QString &status,
                       double similarity,
                       QString *errorMsg = nullptr);

    /**
     * @brief 记录下班打卡（结合当日已有状态按业务规则合并，保留迟到/请假优先级）。
     * @param empId        员工工号。
     * @param workDate     考勤日期（"yyyy-MM-dd"）。
     * @param clockOutTime 下班打卡时间（"HH:mm:ss"）。
     * @param status       本次判定状态（"NORMAL" 或 "EARLY_LEAVE"）。
     * @param similarity   本次人脸比对余弦相似度。
     * @param errorMsg     可选错误输出参数。
     * @return 写入成功返回 true，否则返回 false。
     */
    bool recordClockOut(const QString &empId,
                        const QString &workDate,
                        const QString &clockOutTime,
                        const QString &status,
                        double similarity,
                        QString *errorMsg = nullptr);

    /**
     * @brief 在单个数据库事务内将指定日期闭区间 [startDate, endDate] 全部标记为请假（LEAVE）。
     * @param empId     员工工号。
     * @param startDate 请假起始日期（含）。
     * @param endDate   请假结束日期（含，须 >= startDate）。
     * @param errorMsg  可选错误输出参数。
     * @return 事务提交成功返回 true；任一天失败则整体回滚并返回 false。
     */
    bool markLeaveDateRange(const QString &empId,
                            const QDate &startDate,
                            const QDate &endDate,
                            QString *errorMsg = nullptr);

    /**
     * @brief 查询指定日期全体员工的档案与当日考勤明细（用于日历联动表格）。
     * @param date 目标考勤日期。
     * @return 按工号升序排列的联表考勤列表；无打卡记录者在职标为 ABSENT、离职标为 RESIGNED。
     */
    QVector<common::AttendanceRecord> queryDailyEmployeeAttendance(const QDate &date) const;

    // =========================================================================
    // approval_requests 表 CRUD：自助业务审批工单管理
    // =========================================================================

    /**
     * @brief 新增一条审批申请记录（默认状态为 PENDING）。
     * @param req      审批申请数据（含 reqType、payloadJson、可选 empId/faceImgPath 等）。
     * @param errorMsg 可选错误输出参数。
     * @return 成功返回自增主键 ID（> 0）；失败返回 -1。
     */
    qint64 insertApprovalRequest(const common::ApprovalRequest &req, QString *errorMsg = nullptr);

    /**
     * @brief 查询所有待审批（PENDING）工单，可按申请类型筛选。
     * @param reqType 可选过滤类型（"REGISTER" / "LEAVE" / "RESIGN" / "ADVANCE"），为空则查全部。
     * @return 按申请 ID 升序（先进先出）排列的待审批列表。
     */
    QVector<common::ApprovalRequest> loadPendingApprovals(const QString &reqType = QString()) const;

    /**
     * @brief 按主键 ID 查询单条审批申请详情。
     * @param id     申请单号。
     * @param outReq 输出参数，查到时填充审批单结构体。
     * @return 存在返回 true，否则返回 false。
     */
    bool getApprovalRequest(qint64 id, common::ApprovalRequest &outReq) const;

    /**
     * @brief 更新审批单的审核状态、审核备注及审核时间戳。
     * @param id           申请单号。
     * @param reviewStatus 新状态（"APPROVED" 或 "REJECTED"）。
     * @param reviewNote   管理员审核备注（可选）。
     * @param errorMsg     可选错误输出参数。
     * @return 更新成功且命中记录返回 true，否则返回 false。
     */
    bool updateApprovalStatus(qint64 id,
                              const QString &reviewStatus,
                              const QString &reviewNote = QString(),
                              QString *errorMsg = nullptr);

    // =========================================================================
    // broadcast_logs 表 CRUD：全员广播通知日志
    // =========================================================================

    /**
     * @brief 持久化一条管理员广播通知记录。
     * @param content   广播正文内容。
     * @param createdAt 创建时间字符串（为空时自动填当前时间）。
     * @param errorMsg  可选错误输出参数。
     * @return 成功返回新插入的主键 ID；失败返回 -1。
     */
    qint64 insertBroadcast(const QString &content,
                           const QString &createdAt,
                           QString *errorMsg = nullptr);

    /**
     * @brief 加载最近发送的广播通知历史（最新在前）。
     * @param limit 最大返回条数，默认 50 条。
     * @return 按 id 降序排列的广播日志列表。
     */
    QVector<common::BroadcastLog> loadRecentBroadcasts(int limit = 50) const;

private:
    /**
     * @brief 读取并逐句执行 schema.sql 建表脚本（内置 SQL 行注释剥离逻辑）。
     * @param schemaSqlPath DDL 脚本路径。
     * @param errorMsg      可选错误输出参数。
     * @return 全部语句执行成功返回 true，任一语句出错立即返回 false。
     */
    bool executeSchemaFile(const QString &schemaSqlPath, QString *errorMsg);

    /**
     * @brief 获取当前实例绑定的 QSqlDatabase 句柄（不触发隐式重新打开）。
     * @return 命名连接对应的 QSqlDatabase 轻量子句柄。
     */
    QSqlDatabase database() const;

    // --- 连接状态成员 ---
    QString m_connectionName; ///< Qt 数据库连接唯一名称（基于对象地址生成，防多实例冲突）
    bool m_isOpen = false;    ///< 标记当前连接及初始化流程是否已成功完成
};

#endif // SERVER_DB_DATABASE_MANAGER_H
