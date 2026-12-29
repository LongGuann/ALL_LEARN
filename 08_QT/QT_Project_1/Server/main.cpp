/**
 * @file main.cpp
 * @brief 人脸考勤后台管理服务器（AttendanceServer）的程序入口。
 *
 * 【在 Server 架构中的角色】
 * 本文件负责引导整个服务端桌面应用：
 * 1. 创建唯一的 QApplication 实例，初始化 Qt GUI 平台插件、事件循环及样式系统；
 * 2. 实例化顶层主窗口 ServerWindow（其内部同时作为“组合根”，依次完成 UI 构建、
 *    SQLite 数据库建表、OpenCV YuNet/SFace 模型加载以及 TCP 服务监听）；
 * 3. 显示主窗口并进入阻塞式事件循环，持续响应界面交互与网络 I/O 事件。
 */

#include "ui/server_window.h"

#include <QApplication>

/**
 * @brief 服务端主函数。
 * @param argc 命令行参数个数（透传给 QApplication，以便支持 -platform 等 Qt 标准参数）。
 * @param argv 命令行参数数组。
 * @return 应用程序退出码（0 表示正常退出）。
 */
int main(int argc, char *argv[])
{
    // 必须在创建任何 QWidget 之前构造 QApplication，以初始化 GUI 上下文与主线程事件循环
    QApplication app(argc, argv);

    // 创建服务端主窗口，内部自动装配数据库、人脸识别引擎与 TCP 服务
    ServerWindow w;
    w.show();

    // 进入主事件循环，直到主窗口关闭且退出条件满足后返回
    return app.exec();
}
