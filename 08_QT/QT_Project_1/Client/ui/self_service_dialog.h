/**
 * @file self_service_dialog.h
 * @brief 员工自助业务通用模态弹窗组件声明
 *
 * 【架构定位】
 * 客户端右侧面板提供 4 项员工自助业务入口：
 *   1. 入职注册（录入员工基础信息 + 采集单人正脸照片，提交管理员审核建档）；
 *   2. 请假申请（工号、姓名、请假类型、起止日期、事由）；
 *   3. 离职申请（工号、姓名、预计最后工作日、离职原因）；
 *   4. 出差备用金申请（工号、姓名、目的地、天数、金额、用途说明）。
 *
 * 【设计思路】
 * 这 4 种业务弹窗共享相同的模态生命周期、标题头部、取消/提交按钮栏与前端校验框架，
 * 因此采用单一类 SelfServiceDialog + Type 枚举按需构建表单主体，避免维护 4 个高度重复的
 * Dialog 类；同时弹窗本身不直接依赖摄像头或 TCP 对象，而是通过信号向外请求抓拍/选图，
 * 校验通过后以 QDialog::Accepted 结束，由调用方 ClientWindow 读取 formData() 并发送协议包。
 */

#ifndef CLIENT_UI_SELF_SERVICE_DIALOG_H
#define CLIENT_UI_SELF_SERVICE_DIALOG_H

#include <QByteArray>
#include <QDialog>
#include <QImage>
#include <QMap>
#include <QString>

// 前置声明：表单中按业务类型动态创建的 Qt 输入控件
class QComboBox;
class QDateEdit;
class QDoubleSpinBox;
class QLabel;
class QLineEdit;
class QSpinBox;
class QTextEdit;

/**
 * @brief 员工自助业务模态弹窗（入职注册 / 请假 / 离职 / 出差备用金）
 */
class SelfServiceDialog : public QDialog
{
    Q_OBJECT

public:
    /**
     * @brief 自助业务表单类型枚举
     *
     * 决定弹窗宽度、标题、提交按钮文案、中间表单字段以及 validateForm() 的校验规则。
     */
    enum class Type {
        Register, ///< 入职注册：左侧人像预览采集面板 + 右侧身份资料表单
        Leave,    ///< 请假申请：工号、姓名、类型下拉框、起止日期、事由
        Resign,   ///< 离职申请：工号、姓名、预计最后工作日、离职原因
        Advance   ///< 出差备用金：工号、姓名、目的地、天数、金额、用途说明
    };

    /**
     * @brief 构造指定业务类型的自助申请弹窗
     * @param type   业务表单类型
     * @param parent 父窗口指针（通常为 ClientWindow，用于模态居中与继承样式）
     */
    explicit SelfServiceDialog(Type type, QWidget *parent = nullptr);
    ~SelfServiceDialog() override = default;

    /**
     * @brief 获取当前弹窗对应的业务类型
     * @return 构造时传入的 Type 枚举值
     */
    Type dialogType() const { return m_type; }

    /**
     * @brief 收集当前已构建表单控件中的用户输入，打包为键值映射
     * @return 表单字段名到字符串值的 QMap（仅包含当前表单实际存在的控件字段）
     * @note 由 ClientWindow::onOpenSelfService() 在 dialog.exec() 返回 Accepted 后调用。
     */
    QMap<QString, QString> formData() const;

    // --- 入职注册人像采集接口（仅 Type::Register 模式下使用） ---

    /**
     * @brief 写入由外部（摄像头抓拍或本地选图）质检后返回的人像结果
     * @param preview   用于界面显示的预览图（可能为空，空时显示未采集提示）
     * @param jpegBytes 质检通过后的标准人脸 JPEG 字节流（用于通过 TCP 上传服务端）
     * @param hint      显示在预览框下方的质检结果提示文案
     * @param valid     是否通过前端 YuNet 单人正脸与清晰度质检
     * @note 由 ClientWindow::onOpenSelfService() 中连接抓拍/选图信号的 lambda 回调调用。
     */
    void setCapturedPhoto(const QImage &preview,
                          const QByteArray &jpegBytes,
                          const QString &hint,
                          bool valid);

    /**
     * @brief 获取已通过质检并缓存的人像 JPEG 二进制数据
     * @return 有效 JPEG 字节数组；若未采集或质检未通过则为空
     */
    QByteArray capturedPhotoJpeg() const { return m_photoJpeg; }

    /**
     * @brief 判断是否已具备可提交入职审核的合格人脸照片
     * @return true 表示质检标志为真且 JPEG 数据非空
     */
    bool hasValidPhoto() const { return m_photoValid && !m_photoJpeg.isEmpty(); }

    // --- 出差备用金强类型数值访问接口（避免调用方再对字符串做二次反解析） ---

    /**
     * @brief 获取出差天数数值
     * @return 天数整数值；若当前非 Advance 表单（控件未创建）则返回 0
     */
    int advanceDays() const;

    /**
     * @brief 获取申请备用金金额数值
     * @return 金额双精度浮点数；若当前非 Advance 表单（控件未创建）则返回 0.0
     */
    double advanceAmount() const;

signals:
    /**
     * @brief 用户在入职注册界面点击「摄像头抓拍」按钮时发出
     * @note 由 ClientWindow 连接至 CameraWorker::captureValidFaceJpeg() 并回填 setCapturedPhoto()。
     */
    void capturePhotoRequested();

    /**
     * @brief 用户在入职注册界面点击「选图」按钮时发出
     * @note 由 ClientWindow 打开 QFileDialog 并调用 CameraWorker::validateImageFileForRegister()。
     */
    void selectPhotoRequested();

private slots:
    /**
     * @brief 点击底部提交按钮时的槽函数：先执行前端表单校验，通过才 accept() 关闭弹窗
     */
    void onSubmitClicked();

private:
    /** @brief 构建「入职注册」双栏表单（左侧人像采集区 + 右侧基础资料 QFormLayout） */
    void buildRegisterForm(QWidget *container);
    /** @brief 构建「请假申请」表单 */
    void buildLeaveForm(QWidget *container);
    /** @brief 构建「离职申请」表单 */
    void buildResignForm(QWidget *container);
    /** @brief 构建「出差备用金申请」表单 */
    void buildAdvanceForm(QWidget *container);

    /**
     * @brief 按 m_type 校验必填项、正则格式、日期顺序、数值范围及人脸照片有效性
     * @param[out] errorMsg    校验失败时输出的面向用户的中文错误提示
     * @param[out] focusTarget 校验失败时应自动聚焦的输入控件指针（便于用户直接修改）
     * @return true 表示全部校验通过；false 表示存在不合法字段
     */
    bool validateForm(QString &errorMsg, QWidget *&focusTarget) const;

    // --- 弹窗模式与入职人像采集状态 ---
    Type m_type;                         ///< 当前弹窗对应的业务类型
    QLabel *m_lblPhotoPreview = nullptr; ///< 入职注册人像缩略图预览框（168×168）
    QLabel *m_lblPhotoHint = nullptr;    ///< 人像质检状态提示文字（绿/红反馈）
    QByteArray m_photoJpeg;              ///< 质检通过后的标准人脸 JPEG 字节流
    bool m_photoValid = false;           ///< 当前缓存照片是否通过前端人脸质检

    // --- 员工基础信息输入控件（按 m_type 按需实例化，未使用的保持 nullptr） ---
    QLineEdit *m_editEmpId = nullptr;   ///< 员工工号（请假/离职/备用金使用）
    QLineEdit *m_editName = nullptr;    ///< 员工姓名（四种表单共用）
    QLineEdit *m_editIdCard = nullptr;  ///< 18 位身份证号码（入职注册使用）
    QLineEdit *m_editPhone = nullptr;   ///< 11 位联系电话（入职注册使用）
    QLineEdit *m_editAddress = nullptr; ///< 家庭住址（入职注册使用）

    // --- 业务专属输入控件（按 m_type 按需实例化） ---
    QComboBox *m_comboLeaveType = nullptr;   ///< 请假类型下拉框（事假/病假/年假/调休）
    QDateEdit *m_dateStart = nullptr;        ///< 请假开始日期
    QDateEdit *m_dateEnd = nullptr;          ///< 请假结束日期 或 离职预计最后工作日
    QLineEdit *m_editDestination = nullptr;  ///< 出差目的地
    QSpinBox *m_spinDays = nullptr;          ///< 出差天数（1~365 天）
    QDoubleSpinBox *m_spinAmount = nullptr;  ///< 备用金申请金额（保留两位小数）
    QTextEdit *m_editReason = nullptr;       ///< 多行事由/离职原因/用途说明输入框
};

#endif // CLIENT_UI_SELF_SERVICE_DIALOG_H
