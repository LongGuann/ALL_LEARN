#include <iostream> 
#include <string>
#include <cstdint>

class Server {
private:
    std::string m_name;
    uint16_t m_port;

public:
    Server(const std::string& name, uint16_t port)
        : m_name(name), m_port(port) { 
            std::cout << "构造Server\n";
        }

    virtual ~Server() {
        std::cout << "构析Server\n";
    }

    virtual void start() const {
        std::cout << "启动 " << m_name << ", 监听 " << m_port << "\n";
    }

    virtual std::string handle(const std::string& url) const {

        return "Base can't 处理请求 :" + url + "请求失败";
    }

    void show_info() const {
        std::cout << "Serer(" << m_name << ", " << m_port << ")\n";
    }
    std::string get_name() const { return m_name; }
    uint16_t get_port() const { return m_port; }
};

class ILogger {
protected:
    int m_level;

public:
    ILogger(int level) : m_level(level) {
        std::cout << "构造ILogger\n";
    }
    virtual ~ILogger() {
        std::cout << "析构ILogger\n";
    }

    virtual void log(const std::string& msg) const {
        std::cout << "[LOG][级别 " << m_level << "] " << msg << "\n";
    }

    int get_level() const { return m_level; }
};

class ICode {
protected:
    int m_level;    // 故意与ILogger的私有变量同名

public:
    ICode(int level) : m_level(level) {
        std::cout << "构造ICode\n";
    }
    virtual ~ICode() {
        std::cout << "析构ICode\n";
    }

    virtual std::string encode(const std::string& raw) const {
        return "ENC(" + raw + ")";
    }

    int get_level() const { return m_level; }
};

class FileServer : public Server, public ILogger, public ICode {
private:
    std::string m_log_path;     // log路径

public:
    FileServer(const std::string& name, uint16_t port,
               int logLevel, int codecLevel, const std::string& logPath) 
        : Server(name, port), ILogger(logLevel), ICode(codecLevel), m_log_path(logPath) {
            std::cout << "构造FileServer\n";
        }

    ~FileServer() override {
        std::cout << "析构FileServer\n";
    }

    void serve(const std::string& url) const {
        
        log(url);
        std::cout << encode(url) << "\n";
        std::cout << handle(url) << "\n";

    }
};

void check_identities(FileServer& fs) {
    Server* s = &fs;
    ILogger* l = &fs;
    ICode* c = &fs;
    // 分别调用 s->start()、l->log("hi")、std::cout << c->encode("abc") << "\n"
    s->start();
    l->log("hi");
    // 启动 1, 监听 8080
    // [LOG][级别 2] hi
    // ENC(abc)
    // 三个基对象的地址
    // 0x7ffdb712a950 0x7ffdb712a980 0x7ffdb712a990
    // 三个基对象地址不同 --> 内存中依次拼接
    std::cout << c->encode("abc") << "\n";
    std::cout << "三个基对象的地址\n";
    std::cout << s << " " << l << " " << c << "\n";
}

/*
 *  预测构造顺序:
 *      Server --> ILogger --> Icode --> FileServer
 *  预测构析顺序:
 *      FileServer --> ICode --> ILogger --> Server
 *
 *  如果在FileServer构造函数中先写m_level = 3 此时因为编译器不明确m_level所处位置, 引发了同名函数问题
 *  更改为slogger::m_level = 3 可以解决报错问题 同名函数歧义
 *
 *  调用get_level也是同理
 * */
int main(void) {
    FileServer f("127.0.0.1", 8080, 2, 3, "/log");
    f.serve("./index.html");
    check_identities(f);
    return 0;
}
