#include <ctime>
#include <fstream>
#include <iostream>
#include <ratio>
#include <string>

class FileLogger {
public:
    bool open(const std::string& path) {
        // TODO 1: 保存 m_path，用 std::ios::out | std::ios::app 打开 m_out
        //         返回 m_out.is_open()
        m_path = path;
        m_out.open(path, std::ios::out | std::ios::app);
        return m_out.is_open();
    }

    bool isOpen() const {
        return m_out.is_open();
    }

    void log(int level, const std::string& msg) {
        // TODO 2: 写之前检查 m_out.is_open() && m_out.good()，否则打印 "[日志] 写入失败\n" 并 return
        if(!(m_out.is_open() && m_out.good())) {
            std::cout << "[Log] wirte failed\n";
            return;
        } 
        // TODO 3: 按格式写入："[时间][级别] msg\n"，然后 ++m_lines
        m_out << "[" + nowStr()  + "] ["+ levelToStr(level) + "]" + msg + "\n";
        ++m_lines;
    }

    int lineCount() const {
        return m_lines;
    }

    void close() {
        // TODO 4: 如果 m_out.is_open()，先 m_out.close()
        //         并打印 "日志已关闭，本次写入 " << m_lines << " 行\n"
        if(m_out.is_open()) {
            m_out.close();
            std::cout << "日志已关闭，本次写入 " << m_lines << " 行\n";
        }
    }

private:
    static std::string levelToStr(int level) {
        if (level == 1) return "INFO";
        if (level == 2) return "WARN";
        if (level == 3) return "ERROR";
        return "UNKNOWN";
    }

    static std::string nowStr() {
        std::time_t t = std::time(nullptr);
        char buf[32];
        std::strftime(buf, sizeof(buf), "%Y-%m-%d %H:%M:%S", std::localtime(&t));
        return buf;
    }

    std::ofstream m_out;
    std::string   m_path;
    int           m_lines = 0;
};

int main() {
    FileLogger logger;
    if (!logger.open("logs/hyper.log")) {
        std::cout << "打开日志文件失败\n";
        return 1;
    }

    logger.log(1, "服务器启动，端口 9090");
    logger.log(2, "未知配置项 timeout");
    logger.log(3, "配置文件缺少 logPath，使用默认值");
    logger.close();
    return 0;
}
