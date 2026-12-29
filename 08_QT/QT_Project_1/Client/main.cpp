/**
 * @file main.cpp
 * @brief 考勤与门禁终端（AttendanceClient）应用程序入口。
 *
 * 架构角色：
 * 负责引导 Qt Widgets GUI 运行环境，实例化客户端主窗口 `ClientWindow`（内部统筹
 * 摄像头采集 `CameraWorker`、网络长连接 `TcpClient` 以及自助申请对话框等子模块），
 * 并进入主事件循环持续响应界面交互、视频帧回调与网络报文。
 */

#include "ui/client_window.h"

#include <QApplication>

/**
 * @brief 客户端进程主函数。
 * @param argc 命令行参数个数（透传给 Qt 解析平台参数，如 `-platform offscreen`）。
 * @param argv 命令行参数数组。
 * @return 应用退出码（0 表示正常退出）。
 */
int main(int argc, char *argv[])
{
    // 1. 初始化 Qt Widgets 应用核心对象：建立平台插件（Wayland/X11）、字体渲染与主线程事件循环
    QApplication app(argc, argv);

    // 2. 在栈上创建主窗口：离开 main 作用域时按 C++ RAII 顺序析构窗口及其 Qt 父子对象树，
    //    确保先于 QApplication 销毁，避免析构阶段访问已失效的 Qt 应用上下文
    ClientWindow w;
    w.show();

    // 3. 阻塞进入 Qt 事件循环，持续分发 UI 信号槽、定时器和网络/视频事件，直至窗口关闭退出
    return app.exec();
}
