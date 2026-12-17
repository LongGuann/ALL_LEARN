#ifndef LOGGER_H
#define LOGGER_H

#include<QString>

class QTextBrowser; // 提前声明

// 日志等级
enum class LogLevel {
    Debug,
    Info,
    Warning,
    Critical
};

class Logger {
public:
    explicit Logger(QTextBrowser *browser = nullptr);

    void setBrowser(QTextBrowser *browser);

    // 输出接口
    void log(LogLevel level, const QString& module, const QString& msg);

    // 四个日志等级接口
    void debug(const QString& module, const QString& msg);
    void info(const QString& module, const QString& msg);
    void warning(const QString& module, const QString& msg);
    void critical(const QString& module, const QString& msg);

private:
    // 辅助函数 --> 转换枚举类型
    QString levelToString(LogLevel level) const;

    QTextBrowser *m_browser = nullptr;
};


#endif // LOGGER_H
