#include <cmath>
#include <ios>
#include <iostream>
#include <fstream>
#include <mutex>
#include <ostream>
#include <pthread.h>
#include <string.h>
#include <string>
#include <thread>
#include <vector>

class Singlenton {

    private:
        Singlenton() = default;
        ~Singlenton() = default;

    public:
        static Singlenton& getInstance() {
            static Singlenton instance;
            return instance;
        }
        Singlenton(const Singlenton&) = delete;
        Singlenton& operator = (const Singlenton&) = delete;

};

enum class LogLevel { Info, Warn, Error};

/*
 *  我们把整个 Logger 拆成 4 个小步，一步一步写、每步都能编译跑通：

    第 1 步：让单例在构造时打开文件一次、析构时自动关闭，并验证“全局只有一个实例”。
    第 2 步：加入 LogLevel 枚举和 log() 方法，实现往文件里写日志。
    第 3 步：给 log() 加互斥锁（std::mutex），保证多线程安全。
    第 4 步：在 main() 启动多线程并发写日志做验收。
 * */

class Logger {
public:
    static Logger& getInstance() {
        static Logger instance("log/app.log");
        return instance;
    }

    Logger(const Logger&) = delete;
    Logger& operator = (const Logger&) = delete;

    void log(LogLevel level, const std::string& msg) {
        // 加锁保护file_ 将level 转为字符串并写入file_
        // ::pthread_mutex_lock();
        std::lock_guard<std::mutex> lock(mtx_); // 进函数自动加锁, 出函数自动解锁
        if(!file_.is_open()) return;
        file_ << "[" << levelToString(level) << "] " << msg << '\n';
        file_.flush();
    }

private:
    // ofstream --> C++ 的文件输出流 [只打开一次, 并且自动关闭]
    // 构造时传递: filename, std::ios::app --> 追加添加, 每次在日志末尾进行写入
    // 检查文件是否打开: file.is_open() 
    std::ofstream file_;
    std::mutex mtx_;
    explicit Logger(const std::string& filename) : file_(filename, std::ios::app) {
        // 检查file_, is_open(), 打印一条构造提示验证只打开一次
        if(!file_.is_open())
            std::cerr << "Failed to open log file: " << filename << std::endl;
        else 
            std::cout << "[Logger] 构造: 日志文件已经打开" << std::endl;
    }
    ~Logger() {
        // 若打开则flush/close, 打印构析提示验证程序退出时自动释放
        if(file_.is_open()) {
            file_.flush();
            file_.close();
            std::cout << "[Logger] 构析: 日志文件已经关闭" << std::endl;
        }
    }

    static const char* levelToString(LogLevel level) {
        switch(level) {
            case LogLevel::Info: return "INFO";
            case LogLevel::Warn: return "WARN";
            case LogLevel::Error: return "ERROR";
        }
        return "UNKNOWN";
    }

};

// 线程任务函数
void worker(int thread_id) {
    for(int i = 1; i <= 5; ++i) {
        Logger::getInstance().log(LogLevel::Info, "线程" + std::to_string(thread_id) + " - 第 " + std::to_string(i) + " 条日志");
    }
}

int main(void) {
    // 验证两次Logger::gerInstance()的地址是否一致
    Logger& log1 = Logger::getInstance();
    Logger& log2 = Logger::getInstance();

    std::cout << "log1 address: " << &log1 << std::endl;
    std::cout << "log2 address: " << &log2 << std::endl;

    // 单线程写入测试
    log1.log(LogLevel::Info, "程序启动成功");
    log2.log(LogLevel::Warn, "磁盘空间略低");
    Logger::getInstance().log(LogLevel::Error, "连接超时");

    // 创建多个std::thread 并发写入日志并join()
    std::vector<std::thread> threads;
    for(int id = 1; id <= 3; ++id) 
        threads.emplace_back(worker, id);
    for(auto& t : threads) 
        t.join();
    auto& copy = Logger::getInstance();
    return 0;
}
