/**
 * @file types.h
 * @brief 跨模块共享的业务数据结构（DTO / Entity）定义（Common 模块）。
 *
 * 设计目的：
 * 1. 定义与 SQLite 四张业务表（employees / attendance_records / approval_requests / broadcast_logs）
 *    一一对应的 C++ 结构体，在数据库访问层、网络层、AI 识别引擎与 UI 界面层之间传递结构化数据。
 * 2. 在文件末尾通过 `Q_DECLARE_METATYPE` 向 Qt 元对象系统注册这些自定义类型，
 *    使它们能够安全地通过 Qt 跨线程队列信号槽（QueuedConnection）传输或存入 `QVariant`。
 */

#ifndef COMMON_TYPES_H
#define COMMON_TYPES_H

#include <QByteArray>
#include <QMetaType>
#include <QString>
#include <QtTypes>

namespace common {

/**
 * @brief 员工主档案记录（对应 SQLite `employees` 表）。
 *
 * 用途：保存员工基础身份信息与 SFace 128 维人脸特征模板，供服务端启动时加载到内存特征库
 * （Gallery Cache）以执行 1:N 人脸比对，同时供后台管理端展示和状态维护。
 */
struct EmployeeRecord {
    QString empId;            ///< 员工唯一工号（主键，例如 "E1001"）
    QString name;             ///< 员工姓名
    QString idCard;           ///< 18 位身份证号（全局唯一，用于防止重复入职注册）
    QString phone;            ///< 联系电话
    QString address;          ///< 家庭/现居地址
    QString faceImgPath;      ///< 服务端本地归档的注册人脸原图路径
    QByteArray faceEmbedding; ///< 128 * sizeof(float) = 512 字节 CV_32F 特征向量（原始浮点字节流）
    QString status;           ///< 在职状态："ACTIVE"（在职，参与人脸比对）/ "RESIGNED"（离职，禁止刷脸）
    QString createdAt;        ///< 建档时间（ISO / "yyyy-MM-dd HH:mm:ss" 格式）
};

/**
 * @brief 每日考勤记录视图（对应 `attendance_records` 与 `employees` 联表查询结果）。
 *
 * 用途：不仅承载考勤表自身字段，还冗余携带员工姓名、身份证、联系方式、在职状态与特征录入标记，
 * 方便服务端考勤表格在一次查询后直接渲染完整行数据，避免 UI 逐行二次查库。
 */
struct AttendanceRecord {
    qint64 id = 0;            ///< 考勤记录自增主键（当日尚无打卡记录时为 0）
    QString empId;            ///< 员工工号
    QString empName;          ///< 员工姓名（联表自 employees）
    QString idCard;           ///< 身份证号（联表自 employees）
    QString phone;            ///< 手机号（联表自 employees）
    QString address;          ///< 住址（联表自 employees）
    bool hasEmbedding = false;///< 是否已成功提取 512 字节人脸特征（用于后台直观检查异常档案）
    QString empStatus;        ///< 员工在职状态：ACTIVE / RESIGNED
    QString workDate;         ///< 考勤日期（格式 YYYY-MM-DD）
    QString clockInTime;      ///< 上班打卡时间（格式 HH:MM:SS，未打卡为空）
    QString clockOutTime;     ///< 下班打卡时间（格式 HH:MM:SS，未签退为空）
    QString status;           ///< 当日考勤状态：NORMAL / LATE / EARLY_LEAVE / LEAVE / ABSENT / RESIGNED
    double similarity = 0.0;  ///< 最近一次成功刷脸时的 SFace 余弦相似度（0.0 ~ 1.0）
};

/**
 * @brief 员工自助审批申请记录（对应 SQLite `approval_requests` 表）。
 *
 * 用途：统一承载四种业务申请（入职注册、请假、离职、出差备用金）。
 * 之所以用 `payloadJson` 存储差异化字段，是为了避免为每种申请单独建表，
 * 使审批流转（待审 / 同意 / 驳回）可以用一套通用的数据库逻辑与 UI 列表处理。
 */
struct ApprovalRequest {
    qint64 id = 0;            ///< 申请单自增主键（也作为审批单号返回给客户端）
    QString reqType;          ///< 申请类型：REGISTER（入职）/ LEAVE（请假）/ RESIGN（离职）/ ADVANCE（备用金）
    QString empId;            ///< 申请人工号；注意：REGISTER 入职申请在管理员审批通过分配工号前为空
    QString applicantName;    ///< 申请人姓名
    QString payloadJson;      ///< 各类型申请的差异化详情 JSON 字符串（如请假起止日期、出差金额等）
    QString faceImgPath;      ///< 仅 REGISTER 类型使用：服务端落盘保存的待审人脸照片路径
    QString reviewStatus;     ///< 审批状态：PENDING（待审批）/ APPROVED（已通过）/ REJECTED（已驳回）
    QString reviewNote;       ///< 管理员审批备注或驳回原因
    QString createdAt;        ///< 提交申请时间
    QString reviewedAt;       ///< 管理员完成审批的时间（待审时为空）
};

/**
 * @brief 管理员公告广播历史记录（对应 SQLite `broadcast_logs` 表）。
 *
 * 用途：记录服务端向所有在线考勤终端推送的公告内容及发送时间，
 * 供后台历史公告列表回溯展示。
 */
struct BroadcastLog {
    qint64 id = 0;            ///< 公告自增主键
    QString content;          ///< 公告正文内容
    QString createdAt;        ///< 公告发布时间
};

} // namespace common

// 注意：Q_DECLARE_METATYPE 必须写在全局命名空间中并使用完整限定名，
// 否则 Qt 的跨线程 queued signal/slot 和 QVariant::fromValue() 无法识别该类型。
Q_DECLARE_METATYPE(common::EmployeeRecord)
Q_DECLARE_METATYPE(common::AttendanceRecord)
Q_DECLARE_METATYPE(common::ApprovalRequest)
Q_DECLARE_METATYPE(common::BroadcastLog)

#endif // COMMON_TYPES_H
