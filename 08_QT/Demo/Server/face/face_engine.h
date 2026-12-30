#ifndef FACE_ENGINE_H
#define FACE_ENGINE_H

#include "db/database_manager.h"

#include <QByteArray>
#include <QString>
#include <QVector>

#include <opencv2/objdetect/face.hpp>

// 人脸比对结果
struct FaceMatchResult {
    bool matched = false;   // 是否达到余弦相似度阈值
    QString empNo;          // 最高分员工的工号
    QString name;           // 最高分员工的姓名
    double score = 0.0;     // 最高余弦相似度
};

// 服务端人脸识别引擎（封装 OpenCV YuNet 检测 + SFace 128D 识别）
class FaceEngine
{
public:
    FaceEngine() = default;

    // 加载 YuNet 与 SFace 两个 ONNX 模型文件
    bool loadModels(const QString &yunetPath, const QString &sfacePath);
    bool isReady() const;
    QString lastError() const;

    // 从客户端发来的 JPEG 字节流中检测最大人脸，并提取 128 维 float 特征（512 字节）
    bool extractFeature(const QByteArray &jpegBytes, QByteArray &outFeature);

    // 将待核验特征与数据库中的在职员工底库逐一比对，返回最高分员工与是否命中
    FaceMatchResult matchBest(const QByteArray &queryFeature,
                              const QVector<EmployeeRecord> &gallery,
                              double threshold) const;

private:
    // 计算两条 128 维特征向量的余弦相似度
    double matchCosine(const QByteArray &featA, const QByteArray &featB) const;

    cv::Ptr<cv::FaceDetectorYN> m_detector;
    cv::Ptr<cv::FaceRecognizerSF> m_recognizer;
    QString m_lastError;
};

#endif // FACE_ENGINE_H
