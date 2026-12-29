-- ============================================================================
-- 文件：assets/sql/schema.sql
-- 作用：人脸识别考勤与门禁系统的 SQLite 数据库初始化建表脚本。
--
-- 架构说明：
--   服务端 DatabaseManager 启动时会自动加载本脚本（逐条执行以分号分隔的 DDL 语句），
--   全部采用 IF NOT EXISTS 幂等建表，因此重复启动不会覆盖或清空已有业务数据。
--   四张核心表分别与 Common/include/common/types.h 中的 4 个结构体一一对应：
--     1. employees          -> common::EmployeeRecord
--     2. attendance_records -> common::AttendanceRecord
--     3. approval_requests  -> common::ApprovalRequest
--     4. broadcast_logs     -> common::BroadcastLog
-- ============================================================================

-- 1. 员工主档案表（含 128 维人脸特征向量 BLOB）
-- 设计要点：
--   - emp_id 作为业务主键（如 E1001），被考勤表通过外键引用；
--   - id_card 设 UNIQUE 约束，从数据库层面防止同一人重复审批入职；
--   - face_embedding 以二进制 BLOB 存储 512 字节浮点特征，避免启动时重复跑 SFace 推理。
CREATE TABLE IF NOT EXISTS employees (
    emp_id          TEXT PRIMARY KEY,          -- 工号，如 E1001
    name            TEXT NOT NULL,             -- 员工姓名
    id_card         TEXT NOT NULL UNIQUE,      -- 18 位身份证号（全局唯一）
    phone           TEXT NOT NULL,             -- 联系电话
    address         TEXT NOT NULL,             -- 住址信息
    face_img_path   TEXT NOT NULL,             -- 服务端本地归档的人脸原图路径
    face_embedding  BLOB NOT NULL,             -- 128 * sizeof(float) = 512 字节 CV_32F 特征向量
    status          TEXT NOT NULL DEFAULT 'ACTIVE', -- 在职状态：ACTIVE（在职）/ RESIGNED（已离职）
    created_at      TEXT NOT NULL              -- 建档时间（YYYY-MM-DD HH:MM:SS）
);

-- 2. 每日考勤记录表
-- 设计要点：
--   - UNIQUE(emp_id, work_date) 联合唯一约束确保“每人每天最多一条考勤主记录”，
--     上班打卡插入/更新 clock_in_time，下班签退在同一行更新 clock_out_time；
--   - FOREIGN KEY(emp_id) 配合连接初始化时的 PRAGMA foreign_keys = ON，保证考勤必属于合法员工。
CREATE TABLE IF NOT EXISTS attendance_records (
    id              INTEGER PRIMARY KEY AUTOINCREMENT,
    emp_id          TEXT NOT NULL,             -- 关联 employees.emp_id
    work_date       TEXT NOT NULL,             -- 考勤日期，格式 YYYY-MM-DD
    clock_in_time   TEXT,                      -- 上班打卡时间，格式 HH:MM:SS（未打卡为 NULL）
    clock_out_time  TEXT,                      -- 下班签退时间，格式 HH:MM:SS（未签退为 NULL）
    status          TEXT NOT NULL,             -- 状态：NORMAL / LATE / EARLY_LEAVE / LEAVE / ABSENT
    similarity      REAL DEFAULT 0.0,          -- 刷脸核验时的余弦相似度得分
    UNIQUE(emp_id, work_date),
    FOREIGN KEY(emp_id) REFERENCES employees(emp_id)
);

-- 3. 审批申请表（统一管理：入职 / 请假 / 离职 / 出差备用金）
-- 设计要点：
--   - 采用“通用头字段 + payload_json 扩展体”模式，四种申请共用一套待审/已审工作流；
--   - 入职申请（REGISTER）在管理员审批通过前尚未分配工号，因此 emp_id 允许为 NULL，
--     且 face_img_path 记录客户端上传后暂存的人脸图片路径，供审批通过时提取 SFace 特征。
CREATE TABLE IF NOT EXISTS approval_requests (
    id              INTEGER PRIMARY KEY AUTOINCREMENT,
    req_type        TEXT NOT NULL,             -- 申请类型：REGISTER / LEAVE / RESIGN / ADVANCE
    emp_id          TEXT,                      -- 申请人工号（入职申请审批前为空）
    applicant_name  TEXT NOT NULL,             -- 申请人姓名
    payload_json    TEXT NOT NULL,             -- 各类型申请的结构化差异详情 JSON
    face_img_path   TEXT,                      -- 入职申请提交的人脸原图本地归档路径
    review_status   TEXT NOT NULL DEFAULT 'PENDING', -- 审批状态：PENDING / APPROVED / REJECTED
    review_note     TEXT,                      -- 管理员审批备注或驳回原因
    created_at      TEXT NOT NULL,             -- 申请提交时间
    reviewed_at     TEXT                       -- 审批完成时间（待审时为 NULL）
);

-- 4. 管理员公告广播历史表
-- 设计要点：持久化保存每次从服务端群发给在线考勤终端的公告文本，用于后台审计与历史回顾。
CREATE TABLE IF NOT EXISTS broadcast_logs (
    id              INTEGER PRIMARY KEY AUTOINCREMENT,
    content         TEXT NOT NULL,             -- 公告内容正文
    created_at      TEXT NOT NULL              -- 公告发送时间
);

-- ============================================================================
-- 查询索引（针对高频业务查询条件建立，避免全表扫描）
-- ============================================================================

-- 加速服务端启动加载在职员工人脸特征库（WHERE status = 'ACTIVE'）
CREATE INDEX IF NOT EXISTS idx_employees_status
    ON employees(status);

-- 加速后台按日历日期查询全员当日考勤视图（WHERE work_date = ?）
CREATE INDEX IF NOT EXISTS idx_attendance_work_date
    ON attendance_records(work_date);

-- 加速后台审批页签按“申请类型 + 审批状态”筛选并按创建时间排序
CREATE INDEX IF NOT EXISTS idx_approval_type_status
    ON approval_requests(req_type, review_status, created_at);

-- 加速公告历史列表按发布时间倒序加载最新公告（ORDER BY created_at DESC）
CREATE INDEX IF NOT EXISTS idx_broadcast_created_at
    ON broadcast_logs(created_at DESC);
