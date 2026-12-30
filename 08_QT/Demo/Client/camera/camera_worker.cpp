#include "camera_worker.h"

#include <QBuffer>
#include <QCamera>
#include <QCameraDevice>
#include <QMediaCaptureSession>
#include <QMediaDevices>
#include <QVideoFrame>
#include <QVideoSink>

CameraWorker::CameraWorker(QObject *parent)
    : QObject{parent}
    , m_session(new QMediaCaptureSession(this))
    , m_videoSink(new QVideoSink(this))
{
    m_session->setVideoSink(m_videoSink);

    connect(m_videoSink, &QVideoSink::videoFrameChanged,
            this, &CameraWorker::onVideoFrameChanged);

}

CameraWorker::~CameraWorker() {
    stop();
}

bool CameraWorker::start() {
    if(isRunning()) return true;

    // 获取默认摄像头
    QCameraDevice device = QMediaDevices::defaultVideoInput();
    if(device.isNull()) {
        const auto cameras = QMediaDevices::videoInputs();
        if(!cameras.isEmpty())
            device = cameras.first();
    }
    if(device.isNull()) {

        emit errorOccurred("未检测到可用摄像头设备");
        return false;
    }

    // 清理旧设备, 防止重复启动
    if(m_camera) {
        m_camera->stop();
        m_camera->deleteLater();
        m_camera = nullptr;
    }

    // 创建并绑定默认摄像头
    m_camera = new QCamera(device, this);
    connect(m_camera, &QCamera::errorOccurred,
            this, [this](QCamera::Error, const QString &errorString) {
        emit errorOccurred(QString("摄像头异常: %1").arg(errorString));
    });
    for (const QCameraFormat &fmt : device.videoFormats()) {
        if (fmt.resolution().width() == 640 && fmt.resolution().height() == 480) {
            m_camera->setCameraFormat(fmt);
            break;
        }
    }
    m_session->setCamera(m_camera);
    m_camera->start();

    emit statusChanged(QString("摄像头已经启动: %1").arg(device.description()));
    return true;
}


void CameraWorker::stop()
{
    if (m_camera) {
        m_camera->stop();
        m_session->setCamera(nullptr);
        m_camera->deleteLater();
        m_camera = nullptr;
        emit statusChanged("摄像头已停止");
    }
}

bool CameraWorker::isRunning() const
{
    return m_camera && m_camera->isActive();
}

QImage CameraWorker::latestFrame() const
{
    return m_latestFrame;
}

QByteArray CameraWorker::captureJpeg(int quality) const
{
    if (m_latestFrame.isNull()) {
        return {};
    }
    // 将画面帧转换为JPEG格式, 减少传输文件大小
    QByteArray bytes;
    QBuffer buffer(&bytes);
    buffer.open(QIODevice::WriteOnly);
    m_latestFrame.save(&buffer, "JPEG", quality);
    return bytes;
}

void CameraWorker::onVideoFrameChanged(const QVideoFrame &frame)
{
    if (!frame.isValid()) {
        return;
    }

    QImage img = frame.toImage();
    if (img.isNull()) {
        return;
    }

    m_latestFrame = img;
    emit frameReady(img);
}
