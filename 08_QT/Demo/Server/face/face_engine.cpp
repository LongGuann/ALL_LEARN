#include "face_engine.h"

#include <QFileInfo>
#include <opencv2/core.hpp>
#include <opencv2/imgcodecs.hpp>
#include <vector>

bool FaceEngine::loadModels(const QString &yunetPath, const QString &sfacePath)
{
    if (!QFileInfo::exists(yunetPath)) {
        m_lastError = QString("YuNet 模型不存在: %1").arg(yunetPath);
        return false;
    }
    if (!QFileInfo::exists(sfacePath)) {
        m_lastError = QString("SFace 模型不存在: %1").arg(sfacePath);
        return false;
    }

    try {
        // 创建 YuNet 人脸检测器（输入尺寸先给 320x320，每次检测前按实际图像尺寸更新）
        m_detector = cv::FaceDetectorYN::create(
            yunetPath.toStdString(),
            "",
            cv::Size(320, 320),
            0.7f,   // score_threshold: 置信度低于 0.7 的候选框直接过滤
            0.3f,   // nms_threshold: 非极大值抑制阈值，用于去掉重叠的重复框
            5000    // top_k: 最多保留的候选框数量
        );

        // 创建 SFace 人脸识别器（负责对齐裁剪 + 提取 128 维特征 + 计算相似度）
        m_recognizer = cv::FaceRecognizerSF::create(
            sfacePath.toStdString(),
            ""
        );
    } catch (const cv::Exception &e) {
        m_lastError = QString("OpenCV 加载模型失败: %1").arg(e.what());
        m_detector.release();
        m_recognizer.release();
        return false;
    }

    m_lastError.clear();
    return isReady();
}

bool FaceEngine::isReady() const
{
    return !m_detector.empty() && !m_recognizer.empty();
}

QString FaceEngine::lastError() const
{
    return m_lastError;
}

bool FaceEngine::extractFeature(const QByteArray &jpegBytes, QByteArray &outFeature)
{
    if (!isReady()) {
        m_lastError = "人脸识别引擎未就绪";
        return false;
    }
    if (jpegBytes.isEmpty()) {
        m_lastError = "输入图片数据为空";
        return false;
    }

    try {
        // 1. 将内存中的 JPEG 字节流解码为 OpenCV 的 BGR 彩色矩阵 (cv::Mat)
        std::vector<uchar> buf(jpegBytes.begin(), jpegBytes.end());
        cv::Mat bgr = cv::imdecode(buf, cv::IMREAD_COLOR);
        if (bgr.empty()) {
            m_lastError = "JPEG 图片解码失败";
            return false;
        }

        // 2. 设置 YuNet 输入尺寸为当前图片的真实宽高，并执行人脸检测
        m_detector->setInputSize(bgr.size());
        cv::Mat faces;
        m_detector->detect(bgr, faces);
        if (faces.empty() || faces.rows < 1) {
            m_lastError = "未检测到人脸，请正对摄像头重试";
            return false;
        }

        // 3. 若画面中出现多张脸，选人脸框面积 (w * h) 最大的那一张（即离镜头最近的人）
        int bestRow = 0;
        float maxArea = -1.0f;
        for (int r = 0; r < faces.rows; ++r) {
            const float w = faces.at<float>(r, 2);
            const float h = faces.at<float>(r, 3);
            if (w * h > maxArea) {
                maxArea = w * h;
                bestRow = r;
            }
        }

        // 4. 根据 YuNet 检测出的 5 个关键点（双眼、鼻尖、左右嘴角）做仿射对齐并裁剪出标准人脸图
        cv::Mat alignedFace;
        m_recognizer->alignCrop(bgr, faces.row(bestRow), alignedFace);

        // 5. 提取 128 维浮点特征向量 (1 x 128, CV_32FC1, 共 512 字节)
        cv::Mat featureMat;
        m_recognizer->feature(alignedFace, featureMat);
        cv::Mat continuous = featureMat.isContinuous() ? featureMat : featureMat.clone();

        // 6. 深拷贝到 QByteArray，防止 OpenCV 内部复用缓冲区导致特征被下一次推理覆盖
        const int byteCount = static_cast<int>(continuous.total() * continuous.elemSize());
        outFeature = QByteArray(reinterpret_cast<const char *>(continuous.data), byteCount);

        m_lastError.clear();
        return true;
    } catch (const cv::Exception &e) {
        m_lastError = QString("人脸特征提取异常: %1").arg(e.what());
        return false;
    }
}

double FaceEngine::matchCosine(const QByteArray &featA, const QByteArray &featB) const
{
    if (!isReady() || featA.isEmpty() || featA.size() != featB.size()) {
        return 0.0;
    }

    // 把 512 字节的 QByteArray 重新包装为 1 x 128 的 float 矩阵（不拷贝数据）
    const int dims = featA.size() / static_cast<int>(sizeof(float));
    cv::Mat matA(1, dims, CV_32FC1, const_cast<char *>(featA.constData()));
    cv::Mat matB(1, dims, CV_32FC1, const_cast<char *>(featB.constData()));

    // 使用余弦相似度比对（范围约 [-1, 1]，越大越相似，SFace 官方推荐阈值 0.363 起）
    return m_recognizer->match(matA, matB, cv::FaceRecognizerSF::FR_COSINE);
}

FaceMatchResult FaceEngine::matchBest(const QByteArray &queryFeature,
                                      const QVector<EmployeeRecord> &gallery,
                                      double threshold) const
{
    FaceMatchResult best;
    if (!isReady() || queryFeature.isEmpty()) {
        return best;
    }

    for (const EmployeeRecord &emp : gallery) {
        if (emp.faceFeature.size() != queryFeature.size()) {
            continue;
        }
        const double score = matchCosine(queryFeature, emp.faceFeature);
        if (score > best.score) {
            best.score = score;
            best.empNo = emp.empNo;
            best.name = emp.name;
        }
    }

    best.matched = (!best.empNo.isEmpty() && best.score >= threshold);
    return best;
}
