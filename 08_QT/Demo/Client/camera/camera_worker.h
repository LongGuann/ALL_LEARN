#ifndef CAMERA_WORKER_H
#define CAMERA_WORKER_H

#include <QObject>
#include <QByteArray>
#include <QImage>
#include <QString>

class QCamera;
class QMediaCaptureSession;
class QVideoFrame;
class QVideoSink;

class CameraWorker : public QObject
{
    Q_OBJECT
public:
    explicit CameraWorker(QObject *parent = nullptr);
    ~CameraWorker() override;

    // 启动, 停止默认摄像头
    bool start();
    void stop();
    bool isRunning() const;

    // 供后续“上班打卡 / 下班打卡 / 门禁开锁 / 录入员工”直接抓拍当前画面
    QImage latestFrame() const;
    QByteArray captureJpeg(int quality = 85) const;

signals:
    void frameReady(const QImage &frame);
    void statusChanged(const QString &statusText);
    void errorOccurred(const QString &errorText);

private slots:
    void onVideoFrameChanged(const QVideoFrame &frame);

private:
    QCamera *m_camera = nullptr;
    QMediaCaptureSession *m_session = nullptr;
    QVideoSink *m_videoSink = nullptr;
    QImage m_latestFrame;
};

#endif // CAMERA_WORKER_H
