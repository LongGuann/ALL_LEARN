#include "logger.h"

#include <QDateTime>
#include <QDebug>
#include <QTextBrowser>

Logger::Logger(QTextBrowser *browser)
    : m_browser(browser) {}

void Logger::setBrowser(QTextBrowser *browser) {
    m_browser = browser;
}

QString Logger::levelToString(LogLevel level) const {
    switch (level) {
        case LogLevel::Debug:   return "DEBUG";
        case LogLevel::Info:    return "INFO";
        case LogLevel::Warning: return "WARNING";
        case LogLevel::Critical:return "CRITICAL";
        default: return "UNKNOWN";
    }
}

void Logger::log(LogLevel level, const QString& module, const QString& msg) {
    // 获取时间
    QString time_log = QDateTime::currentDateTime().toString("dd-MM-yyyy HH:mm:ss");
    // 拼接日志 --> 时间 日志等级 模块名 消息内容
    QString line_log = QString("[%1] [%2] [%3] %4").arg(time_log).arg(levelToString(level)).arg(module).arg(msg);
    // 打印日志 终端
    qDebug() << line_log;
    // 打印日志 界面
    if(m_browser != nullptr)
        m_browser->append(line_log);
}

void Logger::debug(const QString &module, const QString &msg){
    // 调用log
    log(LogLevel::Debug, module, msg);
}

void Logger::info(const QString &module, const QString &msg){
    log(LogLevel::Info, module, msg);
}

void Logger::warning(const QString &module, const QString &msg){
    log(LogLevel::Warning, module, msg);
}

void Logger::critical(const QString &module, const QString &msg){
    log(LogLevel::Critical, module, msg);
}
