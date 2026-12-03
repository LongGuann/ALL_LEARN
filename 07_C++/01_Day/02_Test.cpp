#include <algorithm>
#include <cstdio>
#include <iostream>
#include <string>

#define LOGPATH "server.log"
using namespace std;

void print(void) {
    
    using namespace std;

    
    int v[] = {0, 1, 2, 3, 4, 5, 6, 7, 8, 9};

    for(auto i = 0; i != 10; i++) 
        cout << v[i];
    cout << endl;

    // 简化版本for循环
    for(auto x : v)
        cout << x << '\n';

    for(auto x : {10, 21, 32, 43, 54, 65})
        cout << x << '\n';
}

/*
 *  或许可以简化为:
 *      namespace hype_server::logger{
 *
 *      }
 *
 *      namespace hype_server::connfiger{
 *
 *      }
 *
 *      实际上等价于下面的hype_server
 * */

namespace hype_server {
    namespace variable {
        int port = 8888;
        int max_connections = 10000;
        std::string log_path = LOGPATH;
    }

    namespace function {
        void print_hype_server(void) {
            cout << "Ip_port: " << hype_server::variable::port << endl;
            cout << "Max_connections: " << hype_server::variable::max_connections << endl;
        }
    }

    // log 模块
    namespace logger {
        // 1.
        // 定义了一个枚举类型, 包含了日志相关内容
        enum class LogLevel {
            FATAL = 0,  // 致命错误
            ERROR,  // 错误信息
            WARN,   // 警告信息
            INFO,   // 一般信息(默认)
            DEBUG,  // 调试信息
            TRACE,  // 最详细的追踪信息
            NONE    // 关闭所有日志
        };
        // 2. 
        // 对外提供static void set_level(LogLevel level) 接口,设置全局日志级别
        // 分别对应下列函数,统一签名为:
        static void none(const string &msg, const string &file = "", int line = 0);
        static void trace(const string &msg, const string &file = "", int line = 0);
        static void debug(const string &msg, const string &file = "", int line = 0);
        static void info(const string &msg, const string &file = "", int line = 0);
        static void warn(const string &msg, const string &file = "", int line = 0);
        static void error(const string &msg, const string &file = "", int line = 0);
        static void fatal(const string &msg, const string &file = "", int line = 0);

        // 3. 
        // 定义静态成员变量, 存储当前的全局日志级别
        static LogLevel s_level = LogLevel::INFO;

        // 将日志级别枚举转换为字符串, 级别文本左对齐
        static string level_to_string(LogLevel level);

        // 获取本地时间, 返回格式为 YYYY-MM-DD HH:MM;SS
        static string get_timestamp();

        // 核心日志输出函数, 所有公有输出函数委托调用, 内部实现
        // 1. 级别过滤: 当日志级别低于当前全局级别时, 直接返回不输出
        // 2. 输出流选择: ERROR及以上的界别使用标准错误流 std::cerr, 其余使用标准输出str::cout
        // 3. 格式化输出: 按照固定格式拼接时间戳, 日志级别, 线程IO, 文件名行号, 日志内容
        // 4. 线程ID: 使用std::this_thread::get_id()获取当前线程ID并打印
        // 5. 文件名处理: 仅当file非空打印 --> 自动截取文件名, 去除路径前缀
        static void log(LogLevel level, const string &msg, const string &file, int line){
            (void)level;
            (void)msg;
            (void)file;
            (void)line;
        }

        // 便携宏定义
        // 定义7个宏, 调用时仅传入日志内容, 自动填充当前文件名和行号
#define LOG_NONE(msg) server::Logger::none(msg, __FILE__, __LINE__)

        // 日志输出格式
        // [时间戳] [日志级别] [线程ID] [文件名:行号] 日志内容
    }
}


int main(void) {
    // print();    

    hype_server::function::print_hype_server();
    return 0;
}
