/**
 * @file camera_worker.h
 * @brief 客户端摄像头采集与 OpenCV YuNet 端侧人脸质检工作类声明。
 *
 * 架构角色（端云协同中的“端侧质量门禁”）：
 * 本项目采用“Client 轻检测 + Server 重识别”的分工架构：
 * 1. Client 端通过本类采集默认摄像头实时视频流，并用轻量的 OpenCV YuNet 模型在本地实时检测人脸框与
 *    5 个关键点，绘制视觉追踪框给员工提供对齐反馈；
 * 2. 在发起网络刷脸请求或本地选图注册前，先在端侧把关“单人正脸、宽度达标、画面不模糊”，
 *    把无人脸/多人入镜/过远/严重模糊的无效画面拦截在客户端，节省 TCP 带宽与服务端 SFace 算力；
 * 3. 严禁将画有绿色识别框的预览图发送给服务端——本类严格分离“干净原图（m_lastCleanBgr）”与
 *    “叠加标注预览图”，确保服务端提取特征时不受人工绘制线条污染。
 */

#ifndef CLIENT_CAMERA_CAMERA_WORKER_H
#define CLIENT_CAMERA_CAMERA_WORKER_H

#include <QByteArray>
#include <QCamera>
#include <QImage>
#include <QMediaCaptureSession>
#include <QMetaType>
#include <QMutex>
#include <QObject>
#include <QString>
#include <QVideoFrame>
#include <QVideoSink>

#include <opencv2/core.hpp>
#include <opencv2/objdetect/face.hpp>

/**
 * @brief 单默认摄像头采集 + YuNet 端侧人脸检测与画质门禁模块。
 *
 * 生命周期与线程安全说明：
 * - 依托 Qt 父子对象树管理 `QMediaCaptureSession`、`QVideoSink`、`QCamera`；
 * - 由于 Qt6 Multimedia 的 `videoFrameChanged` 回调可能与主线程抓拍/选图校验并发访问
 *   OpenCV 检测器与最新干净帧，所有共享 OpenCV 状态均由 `m_mutex` 互斥锁保护。
 */
class CameraWorker : public QObject
{
    Q_OBJECT

public:
    /**
     * @brief 端侧人脸画质门禁状态枚举。
     *
     * UI 层（`ClientWindow`）依据该状态动态切换顶部提示条颜色与“刷脸打卡/签退/门禁”按钮的可用性。
     */
    enum class FaceQualityStatus {
        NoCamera = 0,   ///< 未检测到可用摄像头设备（仍可使用本地选图完成入职注册）
        ModelMissing,   ///< 本地未找到或无法加载 YuNet ONNX 检测模型
        NoFace,         ///< 当前画面未检测到满足置信度的人脸
        MultipleFaces,  ///< 画面中同时出现 2 张及以上人脸（存在冒打/误识别风险，拒绝放行）
        TooSmall,       ///< 人脸像素宽度低于阈值（距离过远）或拉普拉斯方差过低（画面严重模糊）
        Valid           ///< 单人正脸、尺寸与清晰度全部达标，允许抓拍并上传服务端识别
    };
    Q_ENUM(FaceQualityStatus)

    /**
     * @brief 构造摄像头工作对象，并组装 Qt6 媒体采集管线（CaptureSession -> VideoSink）。
     * @param parent Qt 父对象指针，用于自动托管生命周期。
     */
    explicit CameraWorker(QObject *parent = nullptr);

    /**
     * @brief 析构函数：先断开视频帧信号防止析构期重入，再安全停止并释放摄像头。
     */
    ~CameraWorker() override;

    /**
     * @brief 查找并初始化本地 OpenCV YuNet 人脸检测器。
     * @param modelPath 可选自定义模型路径；为空时自动在常见部署目录中搜索 `kYuNetModelName`。
     * @return `true` 表示模型加载成功；`false` 表示缺失或初始化异常（同时发出状态/错误信号）。
     */
    bool initDetector(const QString &modelPath = QString());

    /**
     * @brief 查询 YuNet 人脸检测器是否已成功加载就绪（线程安全）。
     * @return `true` 表示可以执行人脸检测。
     */
    bool isDetectorReady() const;

    /**
     * @brief 启动默认摄像头视频采集（若检测器尚未初始化会先自动加载）。
     * @return `true` 表示摄像头成功打开并启动；`false` 表示无可用设备（发出 `NoCamera` 状态）。
     */
    bool start();

    /**
     * @brief 停止摄像头采集、释放 `QCamera` 实例并清空缓存的视频帧与检测结果。
     */
    void stop();

    /**
     * @brief 前端质量门禁抓拍：从最新未标注的干净 BGR 帧重新执行 YuNet 校验并编码为 JPEG。
     *
     * 为什么抓拍时还要重跑一次检测而不是直接复用预览缓存？
     * 因为实时预览采用了隔帧检测（省 CPU），抓拍瞬间重跑可保证校验结果与 `cleanBgr` 严格同帧。
     *
     * @param[out] outJpeg    校验通过时输出编码后的干净人脸 JPEG 字节流（直接用于 TCP 发送）。
     * @param[out] outPreview 可选输出：以人脸为中心的扩展裁剪预览图，供注册对话框回显。
     * @param[out] errorMsg   可选输出：质检未通过或编码失败时的中文提示文案。
     * @return `true` 表示画质达标且抓拍成功；`false` 表示被质量门禁拦截或摄像头未就绪。
     */
    bool captureValidFaceJpeg(QByteArray &outJpeg,
                              QImage *outPreview = nullptr,
                              QString *errorMsg = nullptr);

    /**
     * @brief 本地注册照片质检：对用户选择的静态图片文件运行 YuNet 单人正脸校验并编码为 JPEG。
     *
     * 供自助入职对话框的“从本地选图”功能调用，复用与摄像头抓拍完全一致的质检标准。
     *
     * @param[in]  filePath   用户选择的本地图片路径（支持含中文的 UTF-8 路径）。
     * @param[out] outJpeg    质检通过时输出标准化缩放后的 JPEG 字节流。
     * @param[out] outPreview 可选输出：质检通过时输出人脸裁剪图，失败时输出原图方便用户排查原因。
     * @param[out] errorMsg   可选输出：文件读取、解码或人脸质检失败时的具体原因。
     * @return `true` 表示照片合格可提交入职申请；`false` 表示照片不合格或读取失败。
     */
    bool validateImageFileForRegister(const QString &filePath,
                                      QByteArray &outJpeg,
                                      QImage *outPreview = nullptr,
                                      QString *errorMsg = nullptr);

signals:
    /**
     * @brief 新一帧已叠加人脸追踪框的预览图像就绪，通知 UI 刷新摄像头画面。
     * @param frame 水平镜像且已绘制检测框/关键点的 `QImage`（`Format_RGB888`）。
     */
    void frameReady(const QImage &frame);

    /**
     * @brief 当人脸质检状态、人数或置信度发生显著变化时发出，供 UI 更新提示徽标与按钮状态。
     * @param status    最新质检状态枚举。
     * @param faceCount 画面中检测到的人脸数量。
     * @param score     最高人脸检测置信度（0.0 ~ 1.0）。
     * @param hint      可直接展示给员工的中文状态引导提示。
     */
    void faceStatusChanged(CameraWorker::FaceQualityStatus status,
                           int faceCount,
                           float score,
                           const QString &hint);

    /**
     * @brief 模型缺失、无摄像头或底层采集设备报错时发出，供 UI 记录日志或弹窗提醒。
     * @param message 中文错误描述。
     */
    void errorOccurred(const QString &message);

private slots:
    /**
     * @brief 响应 `QVideoSink::videoFrameChanged`，完成帧格式转换、隔帧 YuNet 检测、画框与信号分发。
     * @param frame Qt6 Multimedia 推送的最新一帧视频数据。
     */
    void onVideoFrameChanged(const QVideoFrame &frame);

private:
    /**
     * @brief 按优先级在自定义路径与常见相对部署路径中解析 YuNet ONNX 模型文件的绝对路径。
     * @param customPath 调用方显式传入的模型路径（可为空）。
     * @return 找到时返回规范化绝对路径，未找到返回空字符串。
     */
    static QString resolveYuNetModelPath(const QString &customPath);

    /**
     * @brief 将 OpenCV BGR 格式的 `cv::Mat` 深拷贝转换为 Qt `QImage`（`Format_RGB888`）。
     * @param bgr 输入的 3 通道 BGR 图像。
     * @return 拥有独立像素内存的 `QImage`（可安全跨线程传递）。
     */
    static QImage bgrMatToQImage(const cv::Mat &bgr);

    /**
     * @brief 根据 YuNet 人脸框向外适当扩边（±45%）裁剪头像预览图，用于注册确认界面展示。
     * @param bgr     完整干净的 BGR 图像。
     * @param faceRow YuNet 输出矩阵中对应单张人脸的 1×15 浮点行。
     * @return 裁剪后的头像预览 `QImage`（若框异常则回退为整图）。
     */
    static QImage cropFacePreview(const cv::Mat &bgr, const cv::Mat &faceRow);

    /**
     * @brief 基于拉普拉斯算子方差（Laplacian Variance）计算人脸区域的相对清晰度得分。
     * @param bgr     完整 BGR 图像。
     * @param faceRow YuNet 检测出的单人行（取前 4 列 `x, y, w, h` 截取人脸 ROI）。
     * @return 归一化至 128×128 灰度图后的拉普拉斯二阶导数方差；数值越大越清晰，越低越模糊。
     */
    static double computeFaceSharpness(const cv::Mat &bgr, const cv::Mat &faceRow);

    /**
     * @brief 综合人数、人脸宽度与清晰度，对 YuNet 检测结果执行端侧质量门禁判定。
     * @param[in]  bgr       对应当前帧的干净 BGR 图像（供清晰度计算裁剪 ROI）。
     * @param[in]  faces     YuNet 输出的 `N × 15` 浮点检测矩阵。
     * @param[out] faceCount 输出检测到的人脸总数 `N`。
     * @param[out] bestScore 输出置信度得分（第 14 列）。
     * @param[out] faceWidth 输出单人模式下的人脸框宽度（像素）。
     * @param[out] hint      输出面向员工的中文引导文案。
     * @return 综合判定得到的 `FaceQualityStatus`。
     */
    FaceQualityStatus evaluateFaces(const cv::Mat &bgr,
                                    const cv::Mat &faces,
                                    int &faceCount,
                                    float &bestScore,
                                    float &faceWidth,
                                    QString &hint) const;

    /**
     * @brief 在预览画布副本上绘制状态着色人脸框、四角追踪角标、5 点关键点与置信度标签。
     * @param[in,out] canvas 待绘制的 BGR 图像副本（绝不直接修改 `m_lastCleanBgr`）。
     * @param[in]     faces  YuNet 检测结果矩阵。
     * @param[in]     status 当前质检状态，决定绘制颜色（绿/琥珀/红）与英文标签前缀。
     */
    void drawOverlay(cv::Mat &canvas,
                     const cv::Mat &faces,
                     FaceQualityStatus status) const;

    /**
     * @brief 在调用方已持有 `m_mutex` 锁的前提下执行 YuNet 检测，并按需同步输入分辨率。
     * @param[in]  bgr      待检测的 BGR 图像。
     * @param[out] outFaces 输出 `N × 15` 浮点检测结果矩阵。
     * @return `true` 表示检测已执行；`false` 表示检测器未就绪或输入图为空。
     */
    bool detectOnBgrLocked(const cv::Mat &bgr, cv::Mat &outFaces);

    // --- Qt6 Multimedia 摄像头采集管线（均以 this 为父对象自动析构） ---
    QMediaCaptureSession *m_session = nullptr; ///< 媒体采集会话：桥接摄像头输入源与视频帧接收槽
    QCamera *m_camera = nullptr;               ///< 物理摄像头控制器（start 时创建，stop 时销毁）
    QVideoSink *m_videoSink = nullptr;         ///< 视频帧接收器，每帧触发 videoFrameChanged 信号

    // --- 线程安全保护与 OpenCV YuNet 检测器状态 ---
    mutable QMutex m_mutex;                    ///< 保护检测器、干净帧缓存及状态变量的互斥锁
    cv::Ptr<cv::FaceDetectorYN> m_detector;    ///< OpenCV DNN YuNet 人脸检测模型实例
    cv::Size m_detectorInputSize{0, 0};        ///< 检测器当前配置的输入尺寸（分辨率变化时需 setInputSize）

    // --- 最新视频帧与检测结果缓存 ---
    cv::Mat m_lastCleanBgr;                    ///< 最新一帧未经画框污染的干净 BGR 原图（供抓拍上传）
    cv::Mat m_lastFaces;                       ///< 最近一次 YuNet 推理输出（隔帧跳过检测时复用该框）
    cv::Size m_lastFrameSize{0, 0};            ///< 上一帧尺寸，用于感知分辨率切换并作废旧检测框

    // --- 隔帧推理计数与 UI 状态信号防抖缓存 ---
    quint64 m_frameCounter = 0;                ///< 累计帧计数器（偶数帧跑检测，奇数帧复用结果降 CPU）
    FaceQualityStatus m_lastStatus = FaceQualityStatus::NoCamera; ///< 上一次上报给 UI 的质检状态
    int m_lastFaceCount = -1;                  ///< 上一次上报的人脸数量（初值 -1 保证首帧必发）
    float m_lastScore = 0.0f;                  ///< 上一次上报的置信度（变化 >= 0.05 才重新推送）
};

// 注册枚举到 Qt 元对象系统，确保跨线程信号槽传递 FaceQualityStatus 时能正常序列化
Q_DECLARE_METATYPE(CameraWorker::FaceQualityStatus)

#endif // CLIENT_CAMERA_CAMERA_WORKER_H
