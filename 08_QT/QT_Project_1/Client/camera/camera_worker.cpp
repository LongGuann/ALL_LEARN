/**
 * @file camera_worker.cpp
 * @brief 客户端摄像头采集与 OpenCV YuNet 端侧人脸质检工作类实现。
 *
 * 核心技术亮点说明：
 * 1. Qt6 Multimedia 采集管线：`QCamera` -> `QMediaCaptureSession` -> `QVideoSink` -> `onVideoFrameChanged`。
 * 2. 色彩空间转换链路：`QVideoFrame` -> `QImage(Format_RGB888)` -> `cv::Mat(CV_8UC3)` -> `BGR` + 水平镜像；
 *    回传 UI 时再转回 `RGB888` 并调用 `.copy()` 深拷贝，杜绝局部 `cv::Mat` 析构导致的悬空指针。
 * 3. YuNet 15 维输出布局：`[0..3]` 为人脸框 `(x, y, w, h)`，`[4..13]` 为 5 个人脸关键点坐标，
 *    `[14]` 为人脸置信度分数。
 * 4. 清晰度评估：将人脸 ROI 统一缩放到 128×128 灰度图后计算拉普拉斯算子方差（Laplacian Variance），
 *    消除人脸远近尺度对梯度幅值的影响，有效拦截运动拖影与严重失焦画面。
 */

#include "camera/camera_worker.h"

#include "common/app_config.h"

#include <QCameraDevice>
#include <QCameraFormat>
#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QMediaDevices>
#include <QMutexLocker>

#include <opencv2/imgcodecs.hpp>
#include <opencv2/imgproc.hpp>

#include <algorithm>
#include <cmath>
#include <vector>

namespace {
/// 人脸区域归一化到 128×128 灰度图后的最小拉普拉斯方差阈值；低于此值视为画面严重模糊/失焦
constexpr double kMinFaceLaplacianVar = 10.0;
/// 本地注册选图允许的最大边长（像素）；超过此尺寸时等比缩放，防止超大手机原图拖慢检测与 TCP 传输
constexpr int kMaxRegisterImageSide = 1280;
/// 上传给服务端的 JPEG 压缩质量（0~100）：90 在人脸细节保真度与网络报文体积之间取得平衡
constexpr int kJpegQuality = 90;
} // namespace

// 构造函数：依托 Qt 父子对象树创建采集会话与视频接收槽，并建立帧到达信号连接
CameraWorker::CameraWorker(QObject *parent)
    : QObject(parent)
    , m_session(new QMediaCaptureSession(this))
    , m_videoSink(new QVideoSink(this))
{
    m_session->setVideoSink(m_videoSink);
    connect(m_videoSink, &QVideoSink::videoFrameChanged,
            this, &CameraWorker::onVideoFrameChanged);
}

// 析构函数：先断开视频槽信号防止析构期仍有残留视频帧触发回调，再彻底停止摄像头
CameraWorker::~CameraWorker()
{
    if (m_videoSink) {
        m_videoSink->disconnect(this);
    }
    stop();
}

// 模型路径解析：支持自定义绝对路径，并兼容 Qt Creator 构建目录、可执行文件同级目录与项目根目录运行
QString CameraWorker::resolveYuNetModelPath(const QString &customPath)
{
    if (!customPath.isEmpty() && QFileInfo::exists(customPath)) {
        return customPath;
    }

    const QString modelFile = QString::fromLatin1(common::kYuNetModelName);
    const QString appDir = QCoreApplication::applicationDirPath();
    const QString cwd = QDir::currentPath();

    // 按由近及远的候选顺序逐一探测，确保无论从 IDE 还是命令行启动都能找到 ONNX 模型
    const QStringList candidates = {
        appDir + QStringLiteral("/../assets/models/") + modelFile,
        appDir + QStringLiteral("/assets/models/") + modelFile,
        cwd + QStringLiteral("/../assets/models/") + modelFile,
        cwd + QStringLiteral("/assets/models/") + modelFile,
        QStringLiteral("../assets/models/") + modelFile,
        QStringLiteral("assets/models/") + modelFile
    };

    for (const QString &path : candidates) {
        if (QFileInfo::exists(path)) {
            return QFileInfo(path).canonicalFilePath();
        }
    }
    return {};
}

// 初始化 OpenCV YuNet ONNX 检测器，采用 Common 中统一的置信度与 NMS 阈值
bool CameraWorker::initDetector(const QString &modelPath)
{
    const QString resolved = resolveYuNetModelPath(modelPath);
    if (resolved.isEmpty()) {
        emit faceStatusChanged(FaceQualityStatus::ModelMissing,
                               0,
                               0.0f,
                               QStringLiteral("未找到 YuNet 人脸检测模型（%1）")
                                   .arg(QString::fromLatin1(common::kYuNetModelName)));
        emit errorOccurred(QStringLiteral("未找到本地 YuNet 模型文件：%1")
                               .arg(QString::fromLatin1(common::kYuNetModelName)));
        return false;
    }

    try {
        QMutexLocker locker(&m_mutex);
        // 初始输入尺寸设为 640×480，与摄像头首选分辨率一致；若后续帧尺寸不同会自动 setInputSize
        const cv::Size defaultSize(640, 480);
        m_detector = cv::FaceDetectorYN::create(
            resolved.toStdString(),
            "",
            defaultSize,
            common::kYuNetScoreThreshold,
            common::kYuNetNmsThreshold,
            5000);
        m_detectorInputSize = defaultSize;
        if (m_detector.empty()) {
            emit errorOccurred(QStringLiteral("YuNet 模型初始化失败：%1").arg(resolved));
            return false;
        }
        return true;
    } catch (const cv::Exception &e) {
        emit errorOccurred(QStringLiteral("加载 YuNet 模型异常：%1").arg(QString::fromUtf8(e.what())));
        return false;
    }
}

// 线程安全检查检测器是否可用
bool CameraWorker::isDetectorReady() const
{
    QMutexLocker locker(&m_mutex);
    return !m_detector.empty();
}

// 打开默认摄像头并开始视频流采集
bool CameraWorker::start()
{
    // 先清理可能已存在的旧会话，保证重复调用 start() 幂等安全
    stop();

    if (!isDetectorReady()) {
        initDetector();
    }

    // 枚举系统默认视频输入设备（在无摄像头机器上优雅降级，不崩溃）
    const QCameraDevice device = QMediaDevices::defaultVideoInput();
    if (device.isNull()) {
        emit faceStatusChanged(FaceQualityStatus::NoCamera,
                               0,
                               0.0f,
                               QStringLiteral("未检测到可用摄像头设备（仍可通过「选图」注册）"));
        emit errorOccurred(QStringLiteral("未检测到可用摄像头设备"));
        return false;
    }

    // 将 QCamera 挂在 this 对象树下；同时优先挑选 640×480 格式以兼顾检测精度与高帧率
    m_camera = new QCamera(device, this);
    // 优先选择 640×480 流畅输出分辨率
    for (const QCameraFormat &fmt : device.videoFormats()) {
        if (fmt.resolution().width() == 640 && fmt.resolution().height() == 480) {
            m_camera->setCameraFormat(fmt);
            break;
        }
    }

    // 转发底层摄像头硬件错误给 UI 日志系统
    connect(m_camera, &QCamera::errorOccurred,
            this, [this](QCamera::Error, const QString &errStr) {
                emit errorOccurred(QStringLiteral("摄像头异常：%1").arg(errStr));
            });

    m_session->setCamera(m_camera);
    m_camera->start();
    return true;
}

// 停止摄像头并释放资源与帧缓存
void CameraWorker::stop()
{
    if (m_camera) {
        // 先断连、再停流、再从 session 解绑，最后显式 delete 立即归还系统摄像头句柄
        m_camera->disconnect(this);
        m_camera->stop();
        m_session->setCamera(nullptr);
        delete m_camera;
        m_camera = nullptr;
    }

    QMutexLocker locker(&m_mutex);
    m_lastCleanBgr.release();
    m_lastFaces.release();
    m_lastFrameSize = cv::Size(0, 0);
    m_frameCounter = 0;
}

// 已加锁前提下运行 YuNet 推理：自动适配动态变化的图像尺寸（摄像头流与本地注册照片尺寸往往不同）
bool CameraWorker::detectOnBgrLocked(const cv::Mat &bgr, cv::Mat &outFaces)
{
    if (m_detector.empty() || bgr.empty()) {
        return false;
    }

    // OpenCV FaceDetectorYN 要求每次输入尺寸与 setInputSize 严格一致，否则 detect() 会抛出异常
    const cv::Size sz = bgr.size();
    if (sz != m_detectorInputSize) {
        m_detector->setInputSize(sz);
        m_detectorInputSize = sz;
    }

    outFaces.release();
    m_detector->detect(bgr, outFaces);
    return true;
}

// 计算人脸区域的拉普拉斯方差以评估清晰度（清晰图像边缘梯度大、方差高；模糊图像平滑、方差低）
double CameraWorker::computeFaceSharpness(const cv::Mat &bgr, const cv::Mat &faceRow)
{
    if (bgr.empty() || faceRow.empty() || faceRow.cols < 4) {
        return 0.0;
    }

    // 步骤 1：从 YuNet 行向量读取人脸框 (x, y, w, h) 并裁剪到合法图像边界内，防止越界崩溃
    const int x = std::max(0, static_cast<int>(std::floor(faceRow.at<float>(0, 0))));
    const int y = std::max(0, static_cast<int>(std::floor(faceRow.at<float>(0, 1))));
    const int w = std::min(bgr.cols - x, static_cast<int>(std::ceil(faceRow.at<float>(0, 2))));
    const int h = std::min(bgr.rows - y, static_cast<int>(std::ceil(faceRow.at<float>(0, 3))));
    if (w < 16 || h < 16) {
        return 0.0;
    }

    // 步骤 2：截取人脸 ROI 并转灰度，仅关注亮度高频纹理而非色彩噪声
    cv::Mat roi = bgr(cv::Rect(x, y, w, h));
    cv::Mat gray;
    cv::cvtColor(roi, gray, cv::COLOR_BGR2GRAY);

    // 步骤 3：统一缩放到固定 128×128 尺寸（区域插值 INTER_AREA 抗混叠），
    // 使远近不同的人脸在同一空间尺度下对比清晰度，保证 kMinFaceLaplacianVar 阈值稳定可用
    cv::Mat normGray;
    cv::resize(gray, normGray, cv::Size(128, 128), 0, 0, cv::INTER_AREA);

    // 步骤 4：使用 64 位浮点计算拉普拉斯二阶导数（防止 8U 截断负梯度），最终返回方差 = stddev^2
    cv::Mat lap;
    cv::Laplacian(normGray, lap, CV_64F);
    cv::Scalar mean, stddev;
    cv::meanStdDev(lap, mean, stddev);
    return stddev[0] * stddev[0];
}

// 端侧人脸质量门禁判定状态机：按“无人脸 -> 多人脸 -> 宽度过小 -> 清晰度过低 -> 合格”顺序逐关筛查
CameraWorker::FaceQualityStatus CameraWorker::evaluateFaces(const cv::Mat &bgr,
                                                            const cv::Mat &faces,
                                                            int &faceCount,
                                                            float &bestScore,
                                                            float &faceWidth,
                                                            QString &hint) const
{
    faceCount = faces.empty() ? 0 : faces.rows;
    bestScore = 0.0f;
    faceWidth = 0.0f;

    // 关卡 1：无人脸
    if (faceCount <= 0) {
        hint = QStringLiteral("未检测到人脸，请正对摄像头");
        return FaceQualityStatus::NoFace;
    }

    // 关卡 2：多人入镜（取最高置信度用于展示，同时阻止刷脸避免替人误打卡）
    if (faceCount > 1) {
        for (int i = 0; i < faces.rows; ++i) {
            bestScore = std::max(bestScore, faces.at<float>(i, 14));
        }
        hint = QStringLiteral("检测到 %1 张人脸，请保持单人识别").arg(faceCount);
        return FaceQualityStatus::MultipleFaces;
    }

    // 关卡 3：人脸框像素宽度不足（说明距离摄像头过远，五官像素太少不利于 SFace 提特征）
    faceWidth = faces.at<float>(0, 2);
    bestScore = faces.at<float>(0, 14);
    if (faceWidth < common::kMinFaceWidthPx) {
        hint = QStringLiteral("人脸距离过远（宽度 %1px < %2px），请靠近摄像头")
                   .arg(qRound(faceWidth))
                   .arg(qRound(common::kMinFaceWidthPx));
        return FaceQualityStatus::TooSmall;
    }

    // 关卡 4：拉普拉斯方差模糊检测（过滤快速晃动拖影、镜头遮挡或严重失焦）
    const double sharpness = computeFaceSharpness(bgr, faces.row(0));
    if (sharpness < kMinFaceLaplacianVar) {
        hint = QStringLiteral("画面严重模糊，请保持稳定并对焦后重试");
        return FaceQualityStatus::TooSmall;
    }

    // 全部关卡通过：允许放行抓拍或注册
    hint = QStringLiteral("单人正脸检测正常（宽度 %1px · 置信度 %2%）")
               .arg(qRound(faceWidth))
               .arg(qRound(bestScore * 100.0f));
    return FaceQualityStatus::Valid;
}

// 在预览画布上绘制现代视觉追踪 UI：细边框 + 四角加粗取景角标 + YuNet 5 个关键点 + 置信度铭牌
void CameraWorker::drawOverlay(cv::Mat &canvas,
                               const cv::Mat &faces,
                               FaceQualityStatus status) const
{
    if (canvas.empty() || faces.empty() || faces.rows <= 0) {
        return;
    }

    // OpenCV 使用 BGR 通道顺序：绿色（正常单人）、琥珀色（过小/模糊）、红色（多人）
    cv::Scalar boxColor(94, 197, 34); // #22c55e
    if (status == FaceQualityStatus::TooSmall) {
        boxColor = cv::Scalar(11, 158, 245); // #f59e0b
    } else if (status == FaceQualityStatus::MultipleFaces) {
        boxColor = cv::Scalar(68, 68, 239); // #ef4444
    }

    // YuNet 输出的 5 个面部关键点索引依次为：[4,5]右眼、[6,7]左眼、[8,9]鼻尖、[10,11]右嘴角、[12,13]左嘴角
    static const cv::Scalar kLandmarkColors[5] = {
        cv::Scalar(255, 180, 50),  // 右眼
        cv::Scalar(80, 120, 255),  // 左眼
        cv::Scalar(94, 220, 94),   // 鼻尖
        cv::Scalar(190, 110, 255), // 右嘴角
        cv::Scalar(60, 220, 255)   // 左嘴角
    };

    for (int i = 0; i < faces.rows; ++i) {
        const float fx = faces.at<float>(i, 0);
        const float fy = faces.at<float>(i, 1);
        const float fw = faces.at<float>(i, 2);
        const float fh = faces.at<float>(i, 3);
        const float score = faces.at<float>(i, 14);

        // 将浮点检测框坐标安全钳制到图像有效像素范围内
        const int x1 = std::clamp(static_cast<int>(std::round(fx)), 0, canvas.cols - 1);
        const int y1 = std::clamp(static_cast<int>(std::round(fy)), 0, canvas.rows - 1);
        const int x2 = std::clamp(static_cast<int>(std::round(fx + fw)), 0, canvas.cols - 1);
        const int y2 = std::clamp(static_cast<int>(std::round(fy + fh)), 0, canvas.rows - 1);
        const int w = std::max(1, x2 - x1);
        const int h = std::max(1, y2 - y1);

        // 细参考框 + 四角加粗追踪角标（增强门禁取景仪器的科技感）
        cv::rectangle(canvas, cv::Point(x1, y1), cv::Point(x2, y2), boxColor, 1, cv::LINE_AA);

        const int cornerLen = std::clamp(static_cast<int>(std::min(w, h) * 0.22f), 12, 32);
        const int thickness = 3;

        // 左上角
        cv::line(canvas, cv::Point(x1, y1), cv::Point(x1 + cornerLen, y1), boxColor, thickness, cv::LINE_AA);
        cv::line(canvas, cv::Point(x1, y1), cv::Point(x1, y1 + cornerLen), boxColor, thickness, cv::LINE_AA);
        // 右上角
        cv::line(canvas, cv::Point(x2, y1), cv::Point(x2 - cornerLen, y1), boxColor, thickness, cv::LINE_AA);
        cv::line(canvas, cv::Point(x2, y1), cv::Point(x2, y1 + cornerLen), boxColor, thickness, cv::LINE_AA);
        // 左下角
        cv::line(canvas, cv::Point(x1, y2), cv::Point(x1 + cornerLen, y2), boxColor, thickness, cv::LINE_AA);
        cv::line(canvas, cv::Point(x1, y2), cv::Point(x1, y2 - cornerLen), boxColor, thickness, cv::LINE_AA);
        // 右下角
        cv::line(canvas, cv::Point(x2, y2), cv::Point(x2 - cornerLen, y2), boxColor, thickness, cv::LINE_AA);
        cv::line(canvas, cv::Point(x2, y2), cv::Point(x2, y2 - cornerLen), boxColor, thickness, cv::LINE_AA);

        // 绘制 5 个人脸关键点（白色外描边 + 彩色实心圆点，确保在明暗肤色下均清晰可见）
        for (int k = 0; k < 5; ++k) {
            const int lx = static_cast<int>(std::round(faces.at<float>(i, 4 + k * 2)));
            const int ly = static_cast<int>(std::round(faces.at<float>(i, 5 + k * 2)));
            if (lx >= 0 && lx < canvas.cols && ly >= 0 && ly < canvas.rows) {
                cv::circle(canvas, cv::Point(lx, ly), 3, cv::Scalar(255, 255, 255), -1, cv::LINE_AA);
                cv::circle(canvas, cv::Point(lx, ly), 2, kLandmarkColors[k], -1, cv::LINE_AA);
            }
        }

        // 置信度与尺寸标签（OpenCV 内置 Hershey 字体不支持中文，故使用简明 ASCII 标签）
        std::string label;
        if (status == FaceQualityStatus::MultipleFaces) {
            label = cv::format("Multi #%d %.2f", i + 1, score);
        } else if (status == FaceQualityStatus::TooSmall) {
            label = cv::format("Check %dpx %.2f", static_cast<int>(std::round(fw)), score);
        } else {
            label = cv::format("Face %.2f (%dpx)", score, static_cast<int>(std::round(fw)));
        }

        // 计算文本底框位置：优先贴在人脸框上方；若靠近画面顶部放不下则自动折返到人脸框下方
        int baseline = 0;
        const double fontScale = 0.52;
        const cv::Size textSize = cv::getTextSize(label, cv::FONT_HERSHEY_SIMPLEX, fontScale, 1, &baseline);
        const int labelX = std::clamp(x1, 0, std::max(0, canvas.cols - textSize.width - 10));
        const int labelY = (y1 - textSize.height - 10 >= 0) ? (y1 - 6) : std::min(canvas.rows - 6, y2 + textSize.height + 8);

        cv::rectangle(canvas,
                      cv::Point(labelX, labelY - textSize.height - 4),
                      cv::Point(labelX + textSize.width + 8, labelY + 4),
                      boxColor,
                      cv::FILLED);
        cv::putText(canvas,
                    label,
                    cv::Point(labelX + 4, labelY),
                    cv::FONT_HERSHEY_SIMPLEX,
                    fontScale,
                    cv::Scalar(255, 255, 255),
                    1,
                    cv::LINE_AA);
    }
}

// OpenCV BGR -> Qt QImage(RGB888) 转换辅助函数
QImage CameraWorker::bgrMatToQImage(const cv::Mat &bgr)
{
    if (bgr.empty()) {
        return {};
    }
    cv::Mat rgb;
    cv::cvtColor(bgr, rgb, cv::COLOR_BGR2RGB);
    // 关键细节：QImage(uchar*, ...) 构造函数默认只借用外部缓冲区指针而不拷贝像素，
    // 末尾必须调用 .copy() 深拷贝一份独立内存，否则局部变量 rgb 析构后 QImage 会变成悬空指针！
    return QImage(rgb.data,
                  rgb.cols,
                  rgb.rows,
                  static_cast<int>(rgb.step),
                  QImage::Format_RGB888)
        .copy();
}

// 按人脸框四周各外扩 45% 裁剪自然证件照风格预览图，供入职弹窗直观确认人脸是否居中清晰
QImage CameraWorker::cropFacePreview(const cv::Mat &bgr, const cv::Mat &faceRow)
{
    if (bgr.empty()) {
        return {};
    }
    if (faceRow.empty() || faceRow.cols < 4) {
        return bgrMatToQImage(bgr);
    }

    const float fx = faceRow.at<float>(0, 0);
    const float fy = faceRow.at<float>(0, 1);
    const float fw = faceRow.at<float>(0, 2);
    const float fh = faceRow.at<float>(0, 3);

    const float padX = fw * 0.45f;
    const float padY = fh * 0.45f;
    const int x1 = std::max(0, static_cast<int>(std::floor(fx - padX)));
    const int y1 = std::max(0, static_cast<int>(std::floor(fy - padY)));
    const int x2 = std::min(bgr.cols, static_cast<int>(std::ceil(fx + fw + padX)));
    const int y2 = std::min(bgr.rows, static_cast<int>(std::ceil(fy + fh + padY)));

    if (x2 - x1 < 32 || y2 - y1 < 32) {
        return bgrMatToQImage(bgr);
    }
    return bgrMatToQImage(bgr(cv::Rect(x1, y1, x2 - x1, y2 - y1)));
}

// 实时视频帧核心流水线：格式转换 -> 镜像 -> 缓存干净帧 -> 隔帧 YuNet 检测 -> 画框 -> 通知 UI
void CameraWorker::onVideoFrameChanged(const QVideoFrame &frame)
{
    if (!frame.isValid()) {
        return;
    }

    // 步骤 1：将平台相关像素格式（NV12 / YUYV / BGRA 等）统一转为 QImage 再转为 24 位 RGB888
    const QImage rawImg = frame.toImage();
    if (rawImg.isNull()) {
        return;
    }

    const QImage rgbImg = (rawImg.format() == QImage::Format_RGB888)
                              ? rawImg
                              : rawImg.convertToFormat(QImage::Format_RGB888);
    if (rgbImg.isNull()) {
        return;
    }

    // 步骤 2：以零拷贝视图包装 QImage（传入 bytesPerLine() 兼容行对齐 padding），
    // 再通过 cvtColor 转为 OpenCV 原生 BGR 布局并做水平镜像，使员工看屏幕时符合照镜子直觉
    cv::Mat rgbMat(rgbImg.height(),
                   rgbImg.width(),
                   CV_8UC3,
                   const_cast<uchar *>(rgbImg.bits()),
                   static_cast<size_t>(rgbImg.bytesPerLine()));
    cv::Mat bgr;
    cv::cvtColor(rgbMat, bgr, cv::COLOR_RGB2BGR);
    // 水平镜像，使员工面对屏幕自然如照镜子
    cv::flip(bgr, bgr, 1);

    cv::Mat facesCopy;
    FaceQualityStatus status = FaceQualityStatus::ModelMissing;
    int faceCount = 0;
    float bestScore = 0.0f;
    float faceWidth = 0.0f;
    QString hint;
    bool shouldEmitStatus = false;

    // 步骤 3：临界区内更新干净原图并执行“隔帧（偶数帧）YuNet 检测”
    {
        QMutexLocker locker(&m_mutex);
        // 保存完全干净的 BGR 帧，供用户点击打卡/抓拍时编码上传
        m_lastCleanBgr = bgr.clone();

        // 若摄像头分辨率发生动态变化，立即作废上一帧的旧坐标框，防止框画错位
        if (bgr.size() != m_lastFrameSize) {
            m_lastFrameSize = bgr.size();
            m_lastFaces.release();
        }

        // 隔帧推理优化：每 2 帧运行 1 次 YuNet，在保持画面流畅度的同时将 CPU 占用减半
        const bool runDetection = (!m_detector.empty()) && ((m_frameCounter % 2) == 0);
        ++m_frameCounter;

        if (!m_detector.empty()) {
            if (runDetection) {
                try {
                    detectOnBgrLocked(m_lastCleanBgr, m_lastFaces);
                } catch (const cv::Exception &) {
                    m_lastFaces.release();
                }
            }
            facesCopy = m_lastFaces.clone();
            status = evaluateFaces(m_lastCleanBgr, facesCopy, faceCount, bestScore, faceWidth, hint);
        } else {
            hint = QStringLiteral("YuNet 模型未加载");
        }

        // 状态防抖：仅当状态类别、人数改变或置信度波动 >= 5% 时才发射状态信号，避免每秒 30 次重绘状态栏
        if (status != m_lastStatus || faceCount != m_lastFaceCount || std::fabs(bestScore - m_lastScore) >= 0.05f) {
            m_lastStatus = status;
            m_lastFaceCount = faceCount;
            m_lastScore = bestScore;
            shouldEmitStatus = true;
        }
    }

    // 步骤 4：在独立副本上绘制追踪框并推送到 UI，绝不污染已缓存的 m_lastCleanBgr
    cv::Mat annotated = bgr.clone();
    if (!facesCopy.empty()) {
        drawOverlay(annotated, facesCopy, status);
    }

    emit frameReady(bgrMatToQImage(annotated));
    if (shouldEmitStatus) {
        emit faceStatusChanged(status, faceCount, bestScore, hint);
    }
}

// 抓拍门禁：取出最新干净帧重跑一次 YuNet 严格质检，通过后编码为 JPEG 发往服务端
bool CameraWorker::captureValidFaceJpeg(QByteArray &outJpeg,
                                        QImage *outPreview,
                                        QString *errorMsg)
{
    outJpeg.clear();

    if (!isDetectorReady() && !initDetector()) {
        if (errorMsg) {
            *errorMsg = QStringLiteral("本地 YuNet 人脸检测模型未加载，无法执行前端质检");
        }
        return false;
    }

    // 锁内克隆最新干净帧并同步执行一次 YuNet 检测，确保人脸框与当前抓拍帧 100% 对齐
    cv::Mat cleanBgr;
    cv::Mat faces;
    {
        QMutexLocker locker(&m_mutex);
        if (m_lastCleanBgr.empty()) {
            if (errorMsg) {
                *errorMsg = QStringLiteral("尚未获取到摄像头画面，请确认摄像头已正常开启");
            }
            return false;
        }
        cleanBgr = m_lastCleanBgr.clone();
        try {
            detectOnBgrLocked(cleanBgr, faces);
        } catch (const cv::Exception &e) {
            if (errorMsg) {
                *errorMsg = QStringLiteral("前端人脸检测失败：%1").arg(QString::fromUtf8(e.what()));
            }
            return false;
        }
    }

    // 复核端侧四重质量门禁，不达标则把可读引导文案带回给 UI 提示员工
    int faceCount = 0;
    float bestScore = 0.0f;
    float faceWidth = 0.0f;
    QString hint;
    const FaceQualityStatus status = evaluateFaces(cleanBgr, faces, faceCount, bestScore, faceWidth, hint);
    if (status != FaceQualityStatus::Valid) {
        if (errorMsg) {
            *errorMsg = hint;
        }
        return false;
    }

    // 仅对干净无标注的 cleanBgr 执行 JPEG 编码，保证服务端 SFace 特征提取不受画框干扰
    std::vector<uchar> encoded;
    if (!cv::imencode(".jpg", cleanBgr, encoded, {cv::IMWRITE_JPEG_QUALITY, kJpegQuality}) || encoded.empty()) {
        if (errorMsg) {
            *errorMsg = QStringLiteral("人脸图像 JPEG 编码失败");
        }
        return false;
    }

    outJpeg = QByteArray(reinterpret_cast<const char *>(encoded.data()), static_cast<int>(encoded.size()));
    if (outPreview) {
        *outPreview = cropFacePreview(cleanBgr, faces.row(0));
    }
    return true;
}

// 本地选图入职质检：读取任意本地照片 -> 缩放降载 -> YuNet 单人正脸校验 -> JPEG 标准化编码
bool CameraWorker::validateImageFileForRegister(const QString &filePath,
                                                QByteArray &outJpeg,
                                                QImage *outPreview,
                                                QString *errorMsg)
{
    outJpeg.clear();

    if (!isDetectorReady() && !initDetector()) {
        if (errorMsg) {
            *errorMsg = QStringLiteral("本地 YuNet 人脸检测模型未加载，无法校验照片");
        }
        return false;
    }

    // 关键细节：使用 QFile 读取原始字节再用 cv::imdecode 解码，而非直接调用 cv::imread(path)，
    // 从而在 Linux/Windows 上完美兼容含中文或空格的文件路径。
    QFile file(filePath);
    if (!file.open(QIODevice::ReadOnly)) {
        if (errorMsg) {
            *errorMsg = QStringLiteral("无法读取所选图片文件：%1").arg(file.errorString());
        }
        return false;
    }
    const QByteArray rawBytes = file.readAll();
    if (rawBytes.isEmpty()) {
        if (errorMsg) {
            *errorMsg = QStringLiteral("所选图片文件为空");
        }
        return false;
    }

    std::vector<uchar> buf(rawBytes.begin(), rawBytes.end());
    cv::Mat bgr = cv::imdecode(buf, cv::IMREAD_COLOR);
    if (bgr.empty()) {
        if (errorMsg) {
            *errorMsg = QStringLiteral("图片解码失败，请选择有效的 JPG / PNG / BMP 图片");
        }
        return false;
    }

    // 超大图等比缩放至 1280px 内，保证检测稳定与 TCP 传输轻量（避免 4K 手机照超出协议/内存预算）
    const int maxSide = std::max(bgr.cols, bgr.rows);
    if (maxSide > kMaxRegisterImageSide) {
        const double scale = static_cast<double>(kMaxRegisterImageSide) / static_cast<double>(maxSide);
        cv::Mat resized;
        cv::resize(bgr, resized, cv::Size(), scale, scale, cv::INTER_AREA);
        bgr = resized;
    }

    // 加锁复用同一 YuNet 检测器（与摄像头实时流互斥，避免并发修改 setInputSize 引发竞态）
    cv::Mat faces;
    {
        QMutexLocker locker(&m_mutex);
        try {
            detectOnBgrLocked(bgr, faces);
        } catch (const cv::Exception &e) {
            if (errorMsg) {
                *errorMsg = QStringLiteral("照片人脸检测异常：%1").arg(QString::fromUtf8(e.what()));
            }
            return false;
        }
    }

    // 复用与实时抓拍完全一致的质检标准；若未通过仍回传原图预览，方便用户直观看到为何被拒
    int faceCount = 0;
    float bestScore = 0.0f;
    float faceWidth = 0.0f;
    QString hint;
    const FaceQualityStatus status = evaluateFaces(bgr, faces, faceCount, bestScore, faceWidth, hint);
    if (status != FaceQualityStatus::Valid) {
        if (outPreview) {
            *outPreview = bgrMatToQImage(bgr);
        }
        if (errorMsg) {
            if (status == FaceQualityStatus::NoFace) {
                *errorMsg = QStringLiteral("所选照片未检测到人脸，请重新选择正面清晰照片");
            } else if (status == FaceQualityStatus::MultipleFaces) {
                *errorMsg = QStringLiteral("所选照片检测到 %1 张人脸，仅支持单人正面照").arg(faceCount);
            } else {
                *errorMsg = QStringLiteral("所选照片不合格：%1").arg(hint);
            }
        }
        return false;
    }

    // 统一重新编码为 90% 质量 JPEG，剥离 PNG/BMP 冗余体积与潜在 EXIF 干扰
    std::vector<uchar> encoded;
    if (!cv::imencode(".jpg", bgr, encoded, {cv::IMWRITE_JPEG_QUALITY, kJpegQuality}) || encoded.empty()) {
        if (errorMsg) {
            *errorMsg = QStringLiteral("照片 JPEG 编码失败");
        }
        return false;
    }

    outJpeg = QByteArray(reinterpret_cast<const char *>(encoded.data()), static_cast<int>(encoded.size()));
    if (outPreview) {
        *outPreview = cropFacePreview(bgr, faces.row(0));
    }
    return true;
}
