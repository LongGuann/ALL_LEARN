/**
 * @file face_engine.h
 * @brief 服务端本地人脸检测与 128 维特征识别引擎（FaceEngine）的接口声明。
 *
 * 【在 Server 架构中的角色】
 * 本模块封装了 OpenCV DNN 提供的两阶段人脸算法流水线：
 * 1. 检测与关键点定位（YuNet / cv::FaceDetectorYN）：定位图像中的人脸框及 5 个关键点；
 * 2. 对齐与特征提取（SFace / cv::FaceRecognizerSF）：基于 5 点关键点执行仿射对齐裁剪
 *    （alignCrop），再提取 128 维 float32（固定 512 字节）的人脸嵌入向量，并通过余弦相似度
 *    完成 1:1 或 1:N 身份检索。
 *
 * 【设计考量与线程安全契约】
 * - OpenCV DNN 模型实例内部维护着可变输入尺寸与推理缓存，本身不是线程安全的；
 * - 服务端会在主线程（入职审批提取特征）和 QThreadPool 工作线程（并发考勤/门禁核验）
 *   中同时访问同一个 FaceEngine 实例，因此所有涉及模型加载与推理的接口均通过内部
 *   `mutable QMutex m_mutex` 串行化保护，对外保证线程安全。
 * - 类禁用拷贝构造与拷贝赋值，防止误复制锁对象或底层模型句柄。
 */

#ifndef SERVER_FACE_FACE_ENGINE_H
#define SERVER_FACE_FACE_ENGINE_H

#include "common/types.h"

#include <QByteArray>
#include <QMutex>
#include <QString>
#include <QVector>

#include <opencv2/core.hpp>
#include <opencv2/objdetect/face.hpp>

/**
 * @class FaceEngine
 * @brief 封装 YuNet 人脸检测与 SFace 128D 特征提取/比对的线程安全推理引擎。
 */
class FaceEngine
{
public:
    /**
     * @struct MatchResult
     * @brief 1:N 人脸特征库检索结果。
     *
     * 即使未达到阈值（matched == false），只要特征库非空且比对成功，仍会返回
     * 库中最高相似度 score，便于上层日志审计与客户端展示诊断信息。
     */
    struct MatchResult {
        bool matched = false; ///< 是否命中（最高分 >= threshold 且对应工号非空）
        QString empId;        ///< 命中员工的工号（未命中时为空）
        QString name;         ///< 命中员工的姓名（未命中时为空）
        double score = 0.0;   ///< 最高余弦相似度得分（范围通常在 [-1.0, 1.0]，越接近 1 越相似）
    };

    /// 默认构造：仅初始化空模型指针，需调用 loadModels() 后方可推理。
    FaceEngine() = default;
    /// 默认析构：cv::Ptr 自动释放底层 OpenCV 模型资源。
    ~FaceEngine() = default;

    /// 禁止拷贝构造与拷贝赋值（含 QMutex 成员，且引擎在服务端作为共享单例式成员使用）。
    FaceEngine(const FaceEngine &) = delete;
    FaceEngine &operator=(const FaceEngine &) = delete;

    /**
     * @brief 从本地 ONNX 模型文件加载 YuNet 检测模型与 SFace 识别模型。
     * @param yunetPath YuNet ONNX 文件的绝对或相对路径。
     * @param sfacePath SFace ONNX 文件的绝对或相对路径。
     * @param errorMsg  可选错误输出参数，失败时写入中文错误原因。
     * @return 两个模型均成功加载返回 true；任一失败则回滚清空两者并返回 false。
     * @note 线程安全（内部加锁）。
     */
    bool loadModels(const QString &yunetPath,
                    const QString &sfacePath,
                    QString *errorMsg = nullptr);

    /**
     * @brief 查询人脸检测与识别模型是否均已加载就绪。
     * @return 就绪返回 true，否则返回 false。
     * @note 线程安全（内部加锁）。
     */
    bool isReady() const;

    /**
     * @brief 从 OpenCV 图像矩阵中检测单张人脸并提取 128 维 float32 特征向量。
     * @param bgrMat     输入图像（支持 BGR 3 通道、BGRA 4 通道或灰度 1 通道）。
     * @param outFeature 输出特征字节流，成功时长度固定为 common::kFaceFeatureBytes（512 字节）。
     * @param errorMsg   可选错误输出参数（如无人脸、多人脸、模型未就绪等）。
     * @return 成功提取单人特征返回 true；否则清空 outFeature 并返回 false。
     * @note 线程安全；要求画面中严格仅包含 1 张人脸，以防考勤代刷或入职建档错绑他人。
     */
    bool extractSingleFaceFeature(const cv::Mat &bgrMat,
                                  QByteArray &outFeature,
                                  QString *errorMsg = nullptr) const;

    /**
     * @brief 从编码后的图片字节流（JPG/PNG）解码并提取单人 128 维人脸特征。
     * @param imageBytes 原始图像文件二进制数据（例如 TCP 请求中 Base64 解码后的字节）。
     * @param outFeature 输出 512 字节特征向量。
     * @param errorMsg   可选错误输出参数。
     * @return 解码及特征提取均成功返回 true，否则返回 false。
     * @note 线程安全。
     */
    bool extractSingleFaceFeature(const QByteArray &imageBytes,
                                  QByteArray &outFeature,
                                  QString *errorMsg = nullptr) const;

    /**
     * @brief 从本地图片文件读取并提取单人 128 维人脸特征（主要用于入职审批建档）。
     * @param filePath   人脸照片路径（通过 QFile 读取，兼容中文路径）。
     * @param outFeature 输出 512 字节特征向量。
     * @param errorMsg   可选错误输出参数。
     * @return 读取及特征提取均成功返回 true，否则返回 false。
     * @note 线程安全。
     */
    bool extractSingleFaceFeatureFromFile(const QString &filePath,
                                          QByteArray &outFeature,
                                          QString *errorMsg = nullptr) const;

    /**
     * @brief 计算两个 128 维人脸特征向量的余弦相似度（1:1 比对）。
     * @param featA 特征向量 A（须为 512 字节）。
     * @param featB 特征向量 B（须为 512 字节）。
     * @return 余弦相似度分数；若长度非法或计算异常则返回 0.0。
     * @note 线程安全（内部加锁）。
     */
    double matchCosine(const QByteArray &featA, const QByteArray &featB) const;

    /**
     * @brief 将待测人脸特征与在职员工特征库逐一比对，返回最佳匹配结果（1:N 检索）。
     * @param probeFeat 待核验的 512 字节特征向量。
     * @param gallery   在职员工特征快照列表（通常由 TcpServer 在读锁下拷贝传入）。
     * @param threshold 判定通过的余弦相似度阈值（如 0.40）。
     * @return MatchResult 结构体，包含是否命中、最佳员工信息及最高相似度。
     * @note 线程安全（整轮遍历仅加锁一次，降低锁竞争开销）；自动跳过非 ACTIVE 或特征不完整的记录。
     */
    MatchResult matchBest1ToN(const QByteArray &probeFeat,
                              const QVector<common::EmployeeRecord> &gallery,
                              double threshold) const;

private:
    /**
     * @brief 无锁版余弦相似度计算辅助函数。
     * @param matA 1×128 CV_32F 特征矩阵 A。
     * @param matB 1×128 CV_32F 特征矩阵 B。
     * @return 余弦相似度值。
     * @warning 调用方必须已持有 m_mutex！因 QMutex 为非递归锁，此设计用于避免重复加锁死锁。
     */
    double matchCosineUnlocked(const cv::Mat &matA, const cv::Mat &matB) const;

    // --- 并发同步与模型实例 ---
    mutable QMutex m_mutex;                  ///< 保护 OpenCV DNN 实例的互斥锁（mutable 允许 const 推理方法加锁）
    cv::Ptr<cv::FaceDetectorYN> m_detector;  ///< YuNet 人脸检测与 5 点关键点定位模型
    cv::Ptr<cv::FaceRecognizerSF> m_recognizer; ///< SFace 人脸对齐与 128D 特征提取/比对模型
};

#endif // SERVER_FACE_FACE_ENGINE_H
