/**
 * @file self_service_dialog.cpp
 * @brief 员工自助业务通用模态弹窗（SelfServiceDialog）的实现文件
 *
 * 【核心 Qt6 实现要点】
 * 1. 多表单复用设计：在构造函数中统一搭建「顶部标题 + 动态 bodyWidget + 底部取消/提交按钮栏」
 *    骨架，依据 m_type 分发至对应的 buildXxxForm() 构建差异化表单，最大化复用代码与视觉风格。
 * 2. HiDPI 居中裁剪预览（setCapturedPhoto）：先将目标逻辑尺寸乘以 devicePixelRatioF() 得到
 *    物理像素尺寸，再用 KeepAspectRatioByExpanding + SmoothTransformation 等比缩放并居中裁切，
 *    最后给 QPixmap 写回 DPR，确保高分屏下既清晰锐利又不拉伸变形、不留黑边。
 * 3. 前端正则表达式校验（validateForm）：使用函数内 static const QRegularExpression，避免每次
 *    点击提交都重复编译正则；校验失败时通过 out 参数 focusTarget 自动把输入焦点切回出错控件。
 */

#include "ui/self_service_dialog.h"

#include <QComboBox>
#include <QDate>
#include <QDateEdit>
#include <QDoubleSpinBox>
#include <QFormLayout>
#include <QFrame>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QMessageBox>
#include <QPixmap>
#include <QPushButton>
#include <QRegularExpression>
#include <QSpinBox>
#include <QTextEdit>
#include <QVBoxLayout>

/**
 * @brief 构造自助业务弹窗：配置模态属性、标题与最小宽度，并装配公共外框与业务表单
 */
SelfServiceDialog::SelfServiceDialog(Type type, QWidget *parent)
    : QDialog(parent)
    , m_type(type)
{
    // 设为模态弹窗，用户完成提交或取消前阻塞父窗口交互
    setModal(true);
    // 入职注册包含左右两栏（左侧人像面板 + 右侧表单），需要更宽的最小宽度
    setMinimumWidth(type == Type::Register ? 580 : 500);

    // 根据业务类型决定窗口标题与主提交按钮文案
    QString title;
    QString submitText = QStringLiteral("提交给服务器");
    switch (m_type) {
    case Type::Register:
        title = QStringLiteral("录入员工信息（入职注册）");
        submitText = QStringLiteral("提交入职审核");
        break;
    case Type::Leave:
        title = QStringLiteral("提交请假申请");
        break;
    case Type::Resign:
        title = QStringLiteral("提交离职申请");
        break;
    case Type::Advance:
        title = QStringLiteral("提交出差备用金申请");
        break;
    }
    setWindowTitle(title);

    // 整体垂直布局：标题区 -> 业务表单主体 -> 底部操作按钮行
    auto *rootLayout = new QVBoxLayout(this);
    rootLayout->setContentsMargins(18, 16, 18, 16);
    rootLayout->setSpacing(14);

    auto *lblHeader = new QLabel(title, this);
    lblHeader->setObjectName(QStringLiteral("dialogHeaderTitle"));
    rootLayout->addWidget(lblHeader);

    // 动态构建对应业务类型的表单主体
    auto *bodyWidget = new QWidget(this);
    switch (m_type) {
    case Type::Register:
        buildRegisterForm(bodyWidget);
        break;
    case Type::Leave:
        buildLeaveForm(bodyWidget);
        break;
    case Type::Resign:
        buildResignForm(bodyWidget);
        break;
    case Type::Advance:
        buildAdvanceForm(bodyWidget);
        break;
    }
    rootLayout->addWidget(bodyWidget);

    // 底部右对齐按钮行：「取消」直接 reject，“提交”先走校验槽函数
    auto *btnLayout = new QHBoxLayout();
    btnLayout->addStretch();

    auto *btnCancel = new QPushButton(QStringLiteral("取消"), this);
    btnCancel->setObjectName(QStringLiteral("secondaryBtn"));
    btnCancel->setCursor(Qt::PointingHandCursor);

    auto *btnSubmit = new QPushButton(submitText, this);
    btnSubmit->setObjectName(QStringLiteral("primaryBtn"));
    btnSubmit->setCursor(Qt::PointingHandCursor);

    btnLayout->addWidget(btnCancel);
    btnLayout->addWidget(btnSubmit);
    rootLayout->addLayout(btnLayout);

    connect(btnCancel, &QPushButton::clicked, this, &QDialog::reject);
    connect(btnSubmit, &QPushButton::clicked, this, &SelfServiceDialog::onSubmitClicked);
}

/**
 * @brief 构建「入职注册」双栏表单
 *
 * 左侧（权重 4）：正方形人像预览框 + 「摄像头抓拍」/「选图」按钮 + 质检状态提示；
 * 右侧（权重 6）：姓名、18 位身份证号、11 位手机号、家庭住址四个必填项。
 */
void SelfServiceDialog::buildRegisterForm(QWidget *container)
{
    auto *layout = new QHBoxLayout(container);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->setSpacing(16);

    // 左侧人像采集预览面板（子面板样式由 #subPanel 控制）
    auto *photoPanel = new QFrame(container);
    photoPanel->setObjectName(QStringLiteral("subPanel"));
    auto *photoLayout = new QVBoxLayout(photoPanel);
    photoLayout->setContentsMargins(12, 12, 12, 12);
    photoLayout->setAlignment(Qt::AlignCenter);
    photoLayout->setSpacing(10);

    m_lblPhotoPreview = new QLabel(QStringLiteral("人像预览\n224×224"), photoPanel);
    m_lblPhotoPreview->setObjectName(QStringLiteral("photoPreviewBox"));
    m_lblPhotoPreview->setFixedSize(168, 168);
    m_lblPhotoPreview->setAlignment(Qt::AlignCenter);

    auto *photoBtnRow = new QHBoxLayout();
    photoBtnRow->setSpacing(8);
    auto *btnCapture = new QPushButton(QStringLiteral("摄像头抓拍"), photoPanel);
    btnCapture->setObjectName(QStringLiteral("primaryBtn"));
    btnCapture->setCursor(Qt::PointingHandCursor);

    auto *btnSelect = new QPushButton(QStringLiteral("选图"), photoPanel);
    btnSelect->setObjectName(QStringLiteral("secondaryBtn"));
    btnSelect->setCursor(Qt::PointingHandCursor);

    photoBtnRow->addWidget(btnCapture);
    photoBtnRow->addWidget(btnSelect);

    m_lblPhotoHint = new QLabel(QStringLiteral("请抓拍或选择 1 张清晰正脸照片"), photoPanel);
    m_lblPhotoHint->setObjectName(QStringLiteral("mutedLabel"));
    m_lblPhotoHint->setAlignment(Qt::AlignCenter);
    m_lblPhotoHint->setWordWrap(true);

    photoLayout->addWidget(m_lblPhotoPreview, 0, Qt::AlignCenter);
    photoLayout->addLayout(photoBtnRow);
    photoLayout->addWidget(m_lblPhotoHint);

    // 信号转信号：由外部 ClientWindow 承接摄像头抓拍与本地文件选择逻辑，保持弹窗纯粹聚焦 UI
    connect(btnCapture, &QPushButton::clicked, this, &SelfServiceDialog::capturePhotoRequested);
    connect(btnSelect, &QPushButton::clicked, this, &SelfServiceDialog::selectPhotoRequested);

    // 右侧基础资料表单（配合 setMaxLength 从输入阶段限制长度上限）
    auto *formLayout = new QFormLayout();
    formLayout->setSpacing(10);

    m_editName = new QLineEdit(container);
    m_editName->setPlaceholderText(QStringLiteral("2~20 个字符"));
    m_editName->setMaxLength(20);

    m_editIdCard = new QLineEdit(container);
    m_editIdCard->setPlaceholderText(QStringLiteral("18 位身份证号码（末位支持 X）"));
    m_editIdCard->setMaxLength(18);

    m_editPhone = new QLineEdit(container);
    m_editPhone->setPlaceholderText(QStringLiteral("11 位手机号码"));
    m_editPhone->setMaxLength(11);

    m_editAddress = new QLineEdit(container);
    m_editAddress->setPlaceholderText(QStringLiteral("详细家庭住址"));

    formLayout->addRow(QStringLiteral("姓名 *"), m_editName);
    formLayout->addRow(QStringLiteral("身份证号 *"), m_editIdCard);
    formLayout->addRow(QStringLiteral("联系电话 *"), m_editPhone);
    formLayout->addRow(QStringLiteral("家庭住址 *"), m_editAddress);

    // 按 4:6 比例水平分配左右区域空间
    layout->addWidget(photoPanel, 4);
    layout->addLayout(formLayout, 6);
}

/**
 * @brief 构建「请假申请」表单
 *
 * 起止日期均开启 setCalendarPopup(true) 提供下拉日历选择，并默认初始化为当天日期。
 */
void SelfServiceDialog::buildLeaveForm(QWidget *container)
{
    auto *form = new QFormLayout(container);
    form->setContentsMargins(0, 0, 0, 0);
    form->setSpacing(10);

    m_editEmpId = new QLineEdit(container);
    m_editEmpId->setPlaceholderText(QStringLiteral("例如：E1001"));

    m_editName = new QLineEdit(container);
    m_editName->setPlaceholderText(QStringLiteral("员工姓名"));

    m_comboLeaveType = new QComboBox(container);
    m_comboLeaveType->addItems({
        QStringLiteral("事假"),
        QStringLiteral("病假"),
        QStringLiteral("年假"),
        QStringLiteral("调休")
    });

    // 起止日期放在同一行，视觉上更紧凑且便于对比前后时间
    auto *dateRow = new QHBoxLayout();
    m_dateStart = new QDateEdit(QDate::currentDate(), container);
    m_dateStart->setCalendarPopup(true);
    m_dateStart->setDisplayFormat(QStringLiteral("yyyy-MM-dd"));
    m_dateEnd = new QDateEdit(QDate::currentDate(), container);
    m_dateEnd->setCalendarPopup(true);
    m_dateEnd->setDisplayFormat(QStringLiteral("yyyy-MM-dd"));
    dateRow->addWidget(m_dateStart);
    dateRow->addWidget(new QLabel(QStringLiteral("至"), container));
    dateRow->addWidget(m_dateEnd);

    m_editReason = new QTextEdit(container);
    m_editReason->setPlaceholderText(QStringLiteral("请输入请假事由..."));
    m_editReason->setFixedHeight(84);

    form->addRow(QStringLiteral("工号 *"), m_editEmpId);
    form->addRow(QStringLiteral("姓名 *"), m_editName);
    form->addRow(QStringLiteral("请假类型 *"), m_comboLeaveType);
    form->addRow(QStringLiteral("起止日期 *"), dateRow);
    form->addRow(QStringLiteral("请假事由 *"), m_editReason);
}

/**
 * @brief 构建「离职申请」表单
 *
 * 复用 m_dateEnd 表示预计最后工作日，按劳动法提前 30 天惯例默认设为当前日期加 30 天。
 */
void SelfServiceDialog::buildResignForm(QWidget *container)
{
    auto *form = new QFormLayout(container);
    form->setContentsMargins(0, 0, 0, 0);
    form->setSpacing(10);

    m_editEmpId = new QLineEdit(container);
    m_editEmpId->setPlaceholderText(QStringLiteral("例如：E1003"));

    m_editName = new QLineEdit(container);
    m_editName->setPlaceholderText(QStringLiteral("员工姓名"));

    m_dateEnd = new QDateEdit(QDate::currentDate().addDays(30), container);
    m_dateEnd->setCalendarPopup(true);
    m_dateEnd->setDisplayFormat(QStringLiteral("yyyy-MM-dd"));

    m_editReason = new QTextEdit(container);
    m_editReason->setPlaceholderText(QStringLiteral("离职原因与工作交接说明..."));
    m_editReason->setFixedHeight(84);

    form->addRow(QStringLiteral("工号 *"), m_editEmpId);
    form->addRow(QStringLiteral("姓名 *"), m_editName);
    form->addRow(QStringLiteral("预计最后工作日 *"), m_dateEnd);
    form->addRow(QStringLiteral("离职原因 *"), m_editReason);
}

/**
 * @brief 构建「出差备用金申请」表单
 *
 * 使用 QSpinBox 与 QDoubleSpinBox 分别约束出差天数和申请金额，防止非法字符输入。
 */
void SelfServiceDialog::buildAdvanceForm(QWidget *container)
{
    auto *form = new QFormLayout(container);
    form->setContentsMargins(0, 0, 0, 0);
    form->setSpacing(10);

    m_editEmpId = new QLineEdit(container);
    m_editEmpId->setPlaceholderText(QStringLiteral("例如：E1002"));

    m_editName = new QLineEdit(container);
    m_editName->setPlaceholderText(QStringLiteral("员工姓名"));

    m_editDestination = new QLineEdit(container);
    m_editDestination->setPlaceholderText(QStringLiteral("出差目的地城市/地点"));

    m_spinDays = new QSpinBox(container);
    m_spinDays->setRange(1, 365);
    m_spinDays->setValue(1);
    m_spinDays->setSuffix(QStringLiteral(" 天"));

    m_spinAmount = new QDoubleSpinBox(container);
    m_spinAmount->setRange(0.0, 1000000.0);
    m_spinAmount->setDecimals(2);
    m_spinAmount->setSingleStep(100.0);
    m_spinAmount->setValue(500.0);
    m_spinAmount->setPrefix(QStringLiteral("¥ "));

    m_editReason = new QTextEdit(container);
    m_editReason->setPlaceholderText(QStringLiteral("出差事由与费用用途说明..."));
    m_editReason->setFixedHeight(84);

    form->addRow(QStringLiteral("工号 *"), m_editEmpId);
    form->addRow(QStringLiteral("姓名 *"), m_editName);
    form->addRow(QStringLiteral("出差目的地 *"), m_editDestination);
    form->addRow(QStringLiteral("出差天数 *"), m_spinDays);
    form->addRow(QStringLiteral("申请金额 *"), m_spinAmount);
    form->addRow(QStringLiteral("用途说明 *"), m_editReason);
}

/**
 * @brief 更新入职注册的人像预览图、JPEG 缓存以及质检状态提示
 *
 * 图像缩放采用「HiDPI 物理像素 + KeepAspectRatioByExpanding + 居中裁剪」管线，
 * 效果等同于前端 CSS 的 object-fit: cover，既铺满正方形预览框又保持人脸比例不畸变。
 */
void SelfServiceDialog::setCapturedPhoto(const QImage &preview,
                                         const QByteArray &jpegBytes,
                                         const QString &hint,
                                         bool valid)
{
    // 只有质检通过且 JPEG 数据非空时才视作有效照片，否则清空旧缓存防止误提交上次照片
    m_photoValid = valid && !jpegBytes.isEmpty();
    m_photoJpeg = m_photoValid ? jpegBytes : QByteArray();

    if (m_lblPhotoPreview) {
        if (!preview.isNull()) {
            // 优先取 contentsRect()（扣除 QSS 边框与内边距后的真实绘制区）
            const QSize targetSize = m_lblPhotoPreview->contentsRect().size().isEmpty()
                                         ? m_lblPhotoPreview->size()
                                         : m_lblPhotoPreview->contentsRect().size();
            // 乘以屏幕缩放因子（DPR），在 1.5x/2x 高分屏上按真实物理像素生成位图避免模糊
            const qreal dpr = m_lblPhotoPreview->devicePixelRatioF();
            const QSize pixelSize = targetSize * dpr;
            // 等比放大至两条边都 >= 目标尺寸（KeepAspectRatioByExpanding），确保无留白黑边
            const QImage scaled = preview.scaled(pixelSize,
                                                 Qt::KeepAspectRatioByExpanding,
                                                 Qt::SmoothTransformation);
            // 计算居中裁剪起点并截取精确目标尺寸
            const int cropX = (scaled.width() - pixelSize.width()) / 2;
            const int cropY = (scaled.height() - pixelSize.height()) / 2;
            QPixmap pix = QPixmap::fromImage(
                scaled.copy(cropX, cropY, pixelSize.width(), pixelSize.height()));
            // 告知 Qt 该 QPixmap 的像素密度，使绘制尺寸正好对应逻辑 targetSize
            pix.setDevicePixelRatio(dpr);
            m_lblPhotoPreview->setPixmap(pix);
        } else {
            m_lblPhotoPreview->setPixmap(QPixmap());
            m_lblPhotoPreview->setText(QStringLiteral("未采集到合格人像"));
        }
    }

    if (m_lblPhotoHint) {
        m_lblPhotoHint->setText(hint);
        // 通过局部内联样式直观区分质检通过（绿色）与失败（红色）
        m_lblPhotoHint->setStyleSheet(
            m_photoValid
                ? QStringLiteral("color: #16a34a; font-weight: 600;")
                : QStringLiteral("color: #dc2626; font-weight: 600;"));
    }
}

/**
 * @brief 返回出差天数数值（未构建该控件时安全返回 0）
 */
int SelfServiceDialog::advanceDays() const
{
    return m_spinDays ? m_spinDays->value() : 0;
}

/**
 * @brief 返回申请备用金金额数值（未构建该控件时安全返回 0.0）
 */
double SelfServiceDialog::advanceAmount() const
{
    return m_spinAmount ? m_spinAmount->value() : 0.0;
}

/**
 * @brief 按业务类型对表单全部必填项与格式约束执行前端校验
 *
 * 所有字符串均先 trimmed() 去除首尾空白，避免用户仅输入空格绕过非空检查；
 * 发现首个不合法字段即刻返回 false，并通过 focusTarget 指示应聚焦的控件。
 */
bool SelfServiceDialog::validateForm(QString &errorMsg, QWidget *&focusTarget) const
{
    focusTarget = nullptr;

    switch (m_type) {
    case Type::Register: {
        const QString name = m_editName ? m_editName->text().trimmed() : QString();
        if (name.size() < 2 || name.size() > 20) {
            errorMsg = QStringLiteral("请输入有效姓名（长度需在 2~20 个字符之间）。");
            focusTarget = m_editName;
            return false;
        }

        // 18 位身份证正则：前 17 位为数字，末位校验码可为数字或大小写 X
        // 使用 static const 确保正则表达式在进程生命周期内只编译一次
        const QString idCard = m_editIdCard ? m_editIdCard->text().trimmed() : QString();
        static const QRegularExpression kIdCardRegex(QStringLiteral("^\\d{17}[\\dXx]$"));
        if (!kIdCardRegex.match(idCard).hasMatch()) {
            errorMsg = QStringLiteral("身份证号码格式不正确，请输入 18 位身份证号（末位可为 X）。");
            focusTarget = m_editIdCard;
            return false;
        }

        // 中国大陆手机号正则：1 开头共 11 位纯数字
        const QString phone = m_editPhone ? m_editPhone->text().trimmed() : QString();
        static const QRegularExpression kPhoneRegex(QStringLiteral("^1\\d{10}$"));
        if (!kPhoneRegex.match(phone).hasMatch()) {
            errorMsg = QStringLiteral("联系电话格式不正确，请输入 11 位中国大陆手机号。");
            focusTarget = m_editPhone;
            return false;
        }

        const QString address = m_editAddress ? m_editAddress->text().trimmed() : QString();
        if (address.isEmpty()) {
            errorMsg = QStringLiteral("请输入家庭住址。");
            focusTarget = m_editAddress;
            return false;
        }

        // 入职注册必须附带通过前端 YuNet 质检的人脸照片，供服务端提取 SFace 128 维特征入库
        if (!hasValidPhoto()) {
            errorMsg = QStringLiteral("请先点击「摄像头抓拍」或「选图」，采集 1 张通过质检的单人清晰正脸照片。");
            return false;
        }
        return true;
    }

    case Type::Leave: {
        if (!m_editEmpId || m_editEmpId->text().trimmed().isEmpty()) {
            errorMsg = QStringLiteral("请输入员工工号。");
            focusTarget = m_editEmpId;
            return false;
        }
        if (!m_editName || m_editName->text().trimmed().isEmpty()) {
            errorMsg = QStringLiteral("请输入员工姓名。");
            focusTarget = m_editName;
            return false;
        }
        // 逻辑一致性校验：请假结束日期不得早于开始日期
        if (m_dateStart && m_dateEnd && m_dateEnd->date() < m_dateStart->date()) {
            errorMsg = QStringLiteral("请假结束日期不能早于开始日期。");
            focusTarget = m_dateEnd;
            return false;
        }
        if (!m_editReason || m_editReason->toPlainText().trimmed().isEmpty()) {
            errorMsg = QStringLiteral("请输入请假事由。");
            focusTarget = m_editReason;
            return false;
        }
        return true;
    }

    case Type::Resign: {
        if (!m_editEmpId || m_editEmpId->text().trimmed().isEmpty()) {
            errorMsg = QStringLiteral("请输入员工工号。");
            focusTarget = m_editEmpId;
            return false;
        }
        if (!m_editName || m_editName->text().trimmed().isEmpty()) {
            errorMsg = QStringLiteral("请输入员工姓名。");
            focusTarget = m_editName;
            return false;
        }
        if (!m_editReason || m_editReason->toPlainText().trimmed().isEmpty()) {
            errorMsg = QStringLiteral("请输入离职原因与工作交接说明。");
            focusTarget = m_editReason;
            return false;
        }
        return true;
    }

    case Type::Advance: {
        if (!m_editEmpId || m_editEmpId->text().trimmed().isEmpty()) {
            errorMsg = QStringLiteral("请输入员工工号。");
            focusTarget = m_editEmpId;
            return false;
        }
        if (!m_editName || m_editName->text().trimmed().isEmpty()) {
            errorMsg = QStringLiteral("请输入员工姓名。");
            focusTarget = m_editName;
            return false;
        }
        if (!m_editDestination || m_editDestination->text().trimmed().isEmpty()) {
            errorMsg = QStringLiteral("请输入出差目的地。");
            focusTarget = m_editDestination;
            return false;
        }
        if (!m_spinDays || m_spinDays->value() < 1) {
            errorMsg = QStringLiteral("出差天数必须至少为 1 天。");
            focusTarget = m_spinDays;
            return false;
        }
        if (!m_spinAmount || m_spinAmount->value() <= 0.0) {
            errorMsg = QStringLiteral("申请备用金金额必须大于 0 元。");
            focusTarget = m_spinAmount;
            return false;
        }
        if (!m_editReason || m_editReason->toPlainText().trimmed().isEmpty()) {
            errorMsg = QStringLiteral("请输入出差事由与费用用途说明。");
            focusTarget = m_editReason;
            return false;
        }
        return true;
    }
    }

    return false;
}

/**
 * @brief 提交按钮点击响应：校验失败时弹出警告并自动聚焦错误输入框，校验通过则 accept()
 */
void SelfServiceDialog::onSubmitClicked()
{
    QString errorMsg;
    QWidget *focusTarget = nullptr;
    if (!validateForm(errorMsg, focusTarget)) {
        QMessageBox::warning(this, QStringLiteral("表单校验未通过"), errorMsg);
        if (focusTarget) {
            focusTarget->setFocus();
        }
        return;
    }
    // 结束 exec() 事件循环并返回 QDialog::Accepted，由调用方继续发往服务端
    accept();
}

/**
 * @brief 汇总当前弹窗各输入控件的标准化字符串结果
 *
 * 标准化处理包括：
 * - 文本字段统一 trimmed() 去首尾空格；
 * - 身份证末位小写 x 自动转为大写 X（toUpper()）；
 * - 日期统一格式化为 Qt::ISODate（yyyy-MM-dd），其中离职表单键名为 "leave_date"，请假为 "end_date"；
 * - 金额固定保留两位小数，与服务端协议字段语义对齐。
 */
QMap<QString, QString> SelfServiceDialog::formData() const
{
    QMap<QString, QString> data;
    if (m_editEmpId) data.insert(QStringLiteral("emp_id"), m_editEmpId->text().trimmed());
    if (m_editName) data.insert(QStringLiteral("name"), m_editName->text().trimmed());
    if (m_editIdCard) data.insert(QStringLiteral("id_card"), m_editIdCard->text().trimmed().toUpper());
    if (m_editPhone) data.insert(QStringLiteral("phone"), m_editPhone->text().trimmed());
    if (m_editAddress) data.insert(QStringLiteral("address"), m_editAddress->text().trimmed());
    if (m_comboLeaveType) data.insert(QStringLiteral("leave_type"), m_comboLeaveType->currentText());
    if (m_dateStart) data.insert(QStringLiteral("start_date"), m_dateStart->date().toString(Qt::ISODate));
    if (m_dateEnd) {
        const QString dateStr = m_dateEnd->date().toString(Qt::ISODate);
        if (m_type == Type::Resign) {
            data.insert(QStringLiteral("leave_date"), dateStr);
        } else {
            data.insert(QStringLiteral("end_date"), dateStr);
        }
    }
    if (m_editDestination) data.insert(QStringLiteral("destination"), m_editDestination->text().trimmed());
    if (m_spinDays) data.insert(QStringLiteral("days"), QString::number(m_spinDays->value()));
    if (m_spinAmount) data.insert(QStringLiteral("amount"), QString::number(m_spinAmount->value(), 'f', 2));
    if (m_editReason) data.insert(QStringLiteral("reason"), m_editReason->toPlainText().trimmed());
    return data;
}
