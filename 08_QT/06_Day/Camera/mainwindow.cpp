#include "mainwindow.h"
#include "ui_mainwindow.h"

#include <QMediaDevices>
#include <QCameraDevice>
#include <QDebug>
#include <QCameraFormat>
#include <QComboBox>
#include <QCamera>
#include <QVideoWidget>
#include <QMediaCaptureSession>
#include <QPushButton>
#include <QImageCapture>
#include <QImage>


MainWindow::MainWindow(QWidget *parent)
    : QMainWindow(parent)
    , ui(new Ui::MainWindow)
{
    ui->setupUi(this);
    /*
    QCameraDevice        --> 获取保存当前系统中摄像头的设备名, 描述信息
    QMediaDevices        --> 配合QCameraDevice获取摄像头设备信息
    QCamera              --> 摄像头对象
    QVideoWidget         --> 摄像头显示画面窗口
    QMediaCaptureSession --> 绑定摄像头和显示窗口
    QImageCapture        --> 捕捉保存摄像头拍摄画面

    QCameraDevice        --> Retrieves the device name and descriptive information for cameras available on the current system
    QMediaDevices        --> Used in conjunction with QCameraDevice to obtain camera device information
    QCamera              --> Represents a camera object
    QVideoWidget         --> A widget for displaying the camera feed
    QMediaCaptureSession --> Links the camera to the display widget
    QImageCapture        --> Captures and saves images from the camera feed
*/

    // Create QMediaDevices Object Class
    QMediaDevices *media_devices = new QMediaDevices(this);
    // Give System All Camera
    QList<QCameraDevice> cameras = QMediaDevices::videoInputs();
    if(cameras.isEmpty()) {
        qDebug() << "Not Find Camera";
    }
    // Create CameraListBox
    QComboBox *comboBoxList = new QComboBox(this);
    // Eg: Use Default camera
    // QMediaDevices::defaultVideoInput()
    for (const QCameraDevice &cam : cameras) {
        comboBoxList->addItem(cam.description(), QVariant::fromValue(cam));
    }
    // Create Camera Object
    if(!cameras.isEmpty()) {
        QCameraDevice selectedCam = comboBoxList->currentData().value<QCameraDevice>();
        m_camera = new QCamera(selectedCam, this);
    }
    // Create widget Object
    QWidget *camera_Widget = new QWidget(this);
    camera_Widget->setGeometry(50, 50, 400, 400);   // 摄像头显示容器 Container widget allocated for the camera view
    QVideoWidget *m_videoWidget = new QVideoWidget(camera_Widget);
    m_videoWidget->setGeometry(0, 0, 400, 400);   // 摄像头渲染大小 Active video rendering area of the camera
    // Create Media CaptureSession
    m_captureSession = new QMediaCaptureSession(this);
    m_captureSession->setCamera(m_camera);
    m_captureSession->setVideoOutput(m_videoWidget);

    // Capture and save camera footage

    // Create QImageCapture Object
    /*
        Qt 6 改成由 QMediaCaptureSession 作为“中转枢纽”统一把所有组件绑在一起：
        QCamera (输入) ──▶ QMediaCaptureSession ──┬──▶ QVideoWidget (画面预览)
                                                  └──▶ QImageCapture (拍照抓帧)
    */
    m_imageCaputre = new QImageCapture(this);
    m_captureSession->setImageCapture(m_imageCaputre);

    // Create btn_stopCamera
    QPushButton *btn_stopCamera = new QPushButton(this);
    btn_stopCamera->setGeometry(100, 10 ,80, 30);
    btn_stopCamera->setText("stop");
    connect(btn_stopCamera, &QPushButton::clicked, this, [this, m_videoWidget](){
        // Stop camera
        m_camera->stop();
        m_videoWidget->hide();

    });

    QPushButton *btn_startCamera = new QPushButton(this);
    btn_startCamera->setGeometry(190, 10 ,80, 30);
    btn_startCamera->setText("start");
    connect(btn_startCamera, &QPushButton::clicked, this, [this, m_videoWidget](){
        // Start camera
        m_videoWidget->show();
        m_camera->start();
    });

    // Create btn_capture
    QPushButton *btn_capture = new QPushButton(this);
    btn_capture->setGeometry(280, 10 ,80, 30);
    btn_capture->setText("capture");
    connect(btn_capture, &QPushButton::clicked, this, [this]() {
        if (m_imageCaputre->isReadyForCapture()) {
            // 传入具体路径；如果传空字符串 ""，会自动保存到系统默认的 Pictures 目录
            m_imageCaputre->captureToFile("/home/longguan/Desktop/Project mamenage/ALL_LEARN/Learn/08_QT/06_Day/Camera/camera_capture");
        }
    });
    // Listen imageSave sign
    connect(m_imageCaputre, &QImageCapture::imageSaved, this, [](int id, const QString &fileName) {
        qDebug() << "Photo saved to:" << fileName;
    });
}

MainWindow::~MainWindow()
{
    delete ui;
}
