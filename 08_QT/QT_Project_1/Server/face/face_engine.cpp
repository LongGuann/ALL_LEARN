/**
 * @file face_engine.cpp
 * @brief FaceEngine 的具体实现：完成 YuNet 检测、SFace 仿射对齐、128D 特征提取与余弦比对。
 *
 * 【核心实现机制】
 * 1. 推理尺寸约束：超过 1280px 的高分辨率照片会先等比缩放，控制检测耗时与内存峰值；
 * 2. 互斥保护 OpenCV DNN：由于 cv::FaceDetectorYN::setInputSize() 与推理过程会修改内部状态，
 *    所有模型调用均处于 QMutexLocker 保护区间内；
 * 3. 特征持久化格式：SFace 输出 1×128 的 32 位浮点矩阵（CV_32F），连续化后直接按原始内存布局
 *    拷贝为 512 字节（128 × 4B）的 QByteArray，便于存入 SQLite BLOB 并在比对时零解析还原。
 */

#include "face/face_engine.h"

#include "common/app_config.h"

#include <QFile>
#include <QMutexLocker>

#include <algorithm>
#include <cmath>
#include <cstring>
#include <vector>

#include <opencv2/imgcodecs.hpp>
#include <opencv2/imgproc.hpp>

namespace {
/// 推理前允许的最大图像边长（像素），用于限制超高分辨率照片的检测耗时与内存占用
constexpr int kMaxInferDimension = 1280;

/**
 * @brief 将数据库或内存中的 512 字节特征向量反序列化为 OpenCV 1×128 CV_32F 矩阵。
 * @param bytes 长度须等于 common::kFaceFeatureBytes（512 字节）的特征字节数组。
 * @return 独立持有内存的 1×128 单精度浮点矩阵，可直接传入 SFace::match()。
 */
cv::Mat bytesToFeatureMat(const QByteArray &bytes)
{
    cv::Mat mat(1, common::kFaceFeatureDim, CV_32F);
    std::memcpy(mat.data, bytes.constData(), static_cast<size_t>(common::kFaceFeatureBytes));
    return mat;
}
} // namespace

bool FaceEngine::loadModels(const QString &yunetPath,
                            const QString &sfacePath,
                            QString *errorMsg)
{
    // 1. 先检查 ONNX 模型文件是否存在，给出明确的中文路径提示，避免 OpenCV 抛底层异常
    if (!QFile::exists(yunetPath)) {
        if (errorMsg) {
            *errorMsg = QStringLiteral("未找到 YuNet 人脸检测模型：%1").arg(yunetPath);
        }
        return false;
    }
    if (!QFile::exists(sfacePath)) {
        if (errorMsg) {
            *errorMsg = QStringLiteral("未找到 SFace 人脸识别模型：%1").arg(sfacePath);
        }
        return false;
    }

    // 2. 加锁创建 OpenCV DNN 实例，防止加载期间其他线程读取到半初始化状态
    QMutexLocker locker(&m_mutex);
    try {
        // YuNet 初始输入尺寸给占位值 320x320，实际每次检测前会按工作图尺寸动态调用 setInputSize()；
        // topK=5000 为 OpenCV 默认候选框保留上限，配合 scoreThreshold/nmsThreshold 过滤低分和重叠框
        m_detector = cv::FaceDetectorYN::create(
            yunetPath.toStdString(),
            std::string(),
            cv::Size(320, 320),
            common::kYuNetScoreThreshold,
            common::kYuNetNmsThreshold,
            5000);

        // 加载 SFace 特征提取与比对模型
        m_recognizer = cv::FaceRecognizerSF::create(
            sfacePath.toStdString(),
            std::string());

        // 保证原子就绪语义：任一模型为空则同时释放两者
        if (m_detector.empty() || m_recognizer.empty()) {
            m_detector.release();
            m_recognizer.release();
            if (errorMsg) {
                *errorMsg = QStringLiteral("OpenCV DNN 模型初始化返回空实例");
            }
            return false;
        }
    } catch (const cv::Exception &e) {
        m_detector.release();
        m_recognizer.release();
        if (errorMsg) {
            *errorMsg = QStringLiteral("加载本地人脸模型失败：%1").arg(QString::fromUtf8(e.what()));
        }
        return false;
    }

    return true;
}

bool FaceEngine::isReady() const
{
    QMutexLocker locker(&m_mutex);
    return !m_detector.empty() && !m_recognizer.empty();
}

bool FaceEngine::extractSingleFaceFeature(const cv::Mat &bgrMat,
                                          QByteArray &outFeature,
                                          QString *errorMsg) const
{
    outFeature.clear();

    if (bgrMat.empty()) {
        if (errorMsg) {
            *errorMsg = QStringLiteral("输入图像为空，无法提取人脸特征");
        }
        return false;
    }

    // 1. 通道规范化：YuNet 要求输入为 3 通道 BGR 图像（预处理在加锁前完成，缩短锁持有时间）
    cv::Mat workImg;
    if (bgrMat.channels() == 3) {
        workImg = bgrMat;
    } else if (bgrMat.channels() == 4) {
        cv::cvtColor(bgrMat, workImg, cv::COLOR_BGRA2BGR);
    } else if (bgrMat.channels() == 1) {
        cv::cvtColor(bgrMat, workImg, cv::COLOR_GRAY2BGR);
    } else {
        if (errorMsg) {
            *errorMsg = QStringLiteral("不支持的图像通道数：%1").arg(bgrMat.channels());
        }
        return false;
    }

    // 2. 超大图等比降采样：使用 INTER_AREA 减少缩图锯齿，同时保持人脸纵横比不变
    const int maxDim = std::max(workImg.cols, workImg.rows);
    if (maxDim > kMaxInferDimension) {
        const double scale = static_cast<double>(kMaxInferDimension) / static_cast<double>(maxDim);
        cv::Mat resized;
        cv::resize(workImg, resized, cv::Size(), scale, scale, cv::INTER_AREA);
        workImg = resized;
    }

    // 3. 加锁执行 OpenCV DNN 推理（setInputSize/detect/alignCrop/feature 均非线程安全）
    QMutexLocker locker(&m_mutex);
    if (m_detector.empty() || m_recognizer.empty()) {
        if (errorMsg) {
            *errorMsg = QStringLiteral("服务端人脸模型尚未加载就绪");
        }
        return false;
    }

    try {
        // 3.1 动态同步当前输入分辨率并执行 YuNet 人脸检测，faces 每行包含框坐标 + 5 组关键点 + 置信度
        m_detector->setInputSize(workImg.size());
        cv::Mat faces;
        m_detector->detect(workImg, faces);

        // 3.2 严格单人校验：无人脸或多人同框均拒绝，保证入职建档与考勤核验的唯一性
        if (faces.empty() || faces.rows == 0) {
            if (errorMsg) {
                *errorMsg = QStringLiteral("未检测到人脸，请正对镜头重试");
            }
            return false;
        }
        if (faces.rows > 1) {
            if (errorMsg) {
                *errorMsg = QStringLiteral("检测到 %1 张人脸，请保持单人识别").arg(faces.rows);
            }
            return false;
        }

        // 3.3 依据 YuNet 输出的 5 点关键点（双眼、鼻尖、嘴角）执行仿射变换对齐并裁剪为标准人脸区域
        cv::Mat alignedFace;
        m_recognizer->alignCrop(workImg, faces.row(0), alignedFace);

        // 3.4 通过 SFace 前向推理提取 128 维 float32 人脸特征向量
        cv::Mat feature;
        m_recognizer->feature(alignedFace, feature);

        // 3.5 确保矩阵内存连续后再按字节拷贝（若非连续矩阵则 clone 一份），严格校验 128D CV_32F (512B)
        cv::Mat continuousFeat = feature.isContinuous() ? feature : feature.clone();
        if (continuousFeat.type() != CV_32F || continuousFeat.total() != static_cast<size_t>(common::kFaceFeatureDim)) {
            if (errorMsg) {
                *errorMsg = QStringLiteral("SFace 特征维度异常");
            }
            return false;
        }

        outFeature = QByteArray(reinterpret_cast<const char *>(continuousFeat.data), common::kFaceFeatureBytes);
        return true;
    } catch (const cv::Exception &e) {
        if (errorMsg) {
            *errorMsg = QStringLiteral("人脸特征提取异常：%1").arg(QString::fromUtf8(e.what()));
        }
        return false;
    }
}

bool FaceEngine::extractSingleFaceFeature(const QByteArray &imageBytes,
                                          QByteArray &outFeature,
                                          QString *errorMsg) const
{
    outFeature.clear();
    if (imageBytes.isEmpty()) {
        if (errorMsg) {
            *errorMsg = QStringLiteral("图像数据为空");
        }
        return false;
    }

    // 将压缩图片字节（JPG/PNG）拷贝到连续 vector 后交由 cv::imdecode 解码为 3 通道 BGR 矩阵
    std::vector<uchar> buf(imageBytes.begin(), imageBytes.end());
    cv::Mat decoded = cv::imdecode(buf, cv::IMREAD_COLOR);
    if (decoded.empty()) {
        if (errorMsg) {
            *errorMsg = QStringLiteral("无法解码图像数据（请提供有效的 JPG/PNG 图片）");
        }
        return false;
    }

    return extractSingleFaceFeature(decoded, outFeature, errorMsg);
}

bool FaceEngine::extractSingleFaceFeatureFromFile(const QString &filePath,
                                                  QByteArray &outFeature,
                                                  QString *errorMsg) const
{
    outFeature.clear();

    // 使用 QFile 读取二进制内容再走内存解码，避免 cv::imread 在部分平台上对含中文路径的兼容问题
    QFile file(filePath);
    if (!file.open(QIODevice::ReadOnly)) {
        if (errorMsg) {
            *errorMsg = QStringLiteral("无法读取人脸照片文件：%1").arg(filePath);
        }
        return false;
    }

    const QByteArray bytes = file.readAll();
    file.close();
    return extractSingleFaceFeature(bytes, outFeature, errorMsg);
}

double FaceEngine::matchCosineUnlocked(const cv::Mat &matA, const cv::Mat &matB) const
{
    // 优先使用 OpenCV SFace 内置的余弦相似度计算接口（内部自动执行 L2 归一化）
    if (!m_recognizer.empty()) {
        return m_recognizer->match(matA, matB, cv::FaceRecognizerSF::DisType::FR_COSINE);
    }

    // 兜底纯数学余弦相似度实现（当仅用于单元测试且未加载模型时仍可正常计算）
    const double normA = cv::norm(matA, cv::NORM_L2);
    const double normB = cv::norm(matB, cv::NORM_L2);
    if (normA <= 1e-12 || normB <= 1e-12) {
        return 0.0;
    }
    return matA.dot(matB) / (normA * normB);
}

double FaceEngine::matchCosine(const QByteArray &featA, const QByteArray &featB) const
{
    // 严格检查字节长度，避免后续 memcpy 越界
    if (featA.size() != common::kFaceFeatureBytes || featB.size() != common::kFaceFeatureBytes) {
        return 0.0;
    }

    const cv::Mat matA = bytesToFeatureMat(featA);
    const cv::Mat matB = bytesToFeatureMat(featB);

    QMutexLocker locker(&m_mutex);
    try {
        return matchCosineUnlocked(matA, matB);
    } catch (const cv::Exception &) {
        return 0.0;
    }
}

FaceEngine::MatchResult FaceEngine::matchBest1ToN(const QByteArray &probeFeat,
                                                  const QVector<common::EmployeeRecord> &gallery,
                                                  double threshold) const
{
    MatchResult result;
    if (probeFeat.size() != common::kFaceFeatureBytes || gallery.isEmpty()) {
        return result;
    }

    // 先将待核验特征反序列化一次，复用至整个 1:N 循环
    const cv::Mat probeMat = bytesToFeatureMat(probeFeat);

    // 整轮 1:N 遍历只加锁一次，减少频繁加解锁带来的调度开销
    QMutexLocker locker(&m_mutex);
    double bestScore = -1.0;
    QString bestEmpId;
    QString bestName;

    for (const auto &emp : gallery) {
        // 防御性过滤：仅允许在职员工且具备完整 512B 特征向量的记录参与比对
        if (emp.status != QStringLiteral("ACTIVE")) {
            continue;
        }
        if (emp.faceEmbedding.size() != common::kFaceFeatureBytes) {
            continue;
        }

        const cv::Mat galleryMat = bytesToFeatureMat(emp.faceEmbedding);
        double score = 0.0;
        try {
            score = matchCosineUnlocked(probeMat, galleryMat);
        } catch (const cv::Exception &) {
            continue;
        }

        // 记录最高分候选者（Top-1）
        if (score > bestScore) {
            bestScore = score;
            bestEmpId = emp.empId;
            bestName = emp.name;
        }
    }

    // 无论是否超过阈值，只要存在有效非负最高分就写入 result.score 供上层反馈
    if (bestScore >= 0.0) {
        result.score = bestScore;
    }
    // 只有最高相似度达到或超过阈值时才判定为识别通过
    if (bestScore >= threshold && !bestEmpId.isEmpty()) {
        result.matched = true;
        result.empId = bestEmpId;
        result.name = bestName;
    }

    return result;
}
