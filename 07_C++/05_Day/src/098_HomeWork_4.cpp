#include <cstddef>
#include <iostream>
#include <ostream>
#include <string>
#include <cstdint>
class HealthChecker;  // 前向声明

class Server {
private:
    std::string m_name;
    uint16_t m_port;

public:
    Server(const std::string& name, uint16_t port)
        : m_name(name), m_port(port) {}
    virtual ~Server() = default;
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
    // 第 1 步：友元函数（用于 cout << s）
    friend std::ostream& operator<<(std::ostream& os, const Server& s);
    // 第 2 步：友元类（授权 HealthChecker 直接读取私有成员）
    friend class HealthChecker;
};

// 类外定义：不写 friend、不写 Server::
std::ostream& operator<<(std::ostream& os, const Server& s) {
    return os << "Server(" << s.m_name << ", " << s.m_port << ")";
}

class HttpServer : public Server {
private:
    std::string m_doc_root;

public:
    HttpServer(const std::string& name, uint16_t port, const std::string& docRoot)
        : Server(name, port), m_doc_root(docRoot) {}
    void start() const override {
        std::cout << "启动<" << get_name() << "> 监听<" << get_port() << "> 根目录<" << m_doc_root << ">\n";
    }

    // override 关键字：派生类重写虚函数时务必带上 const override，
    // 如果函数名、参数或 const 漏写，编译器会直接报错帮你兜底
    std::string handle(const std::string& url) const override {
        return "GET" + url + "--> 返回 " + m_doc_root + url;
    }
};

class EchoServer : public Server {
private:
    uint16_t m_max_len;

public:
    EchoServer(const std::string& name, uint16_t port, uint16_t maxlen)
        : Server(name, port), m_max_len(maxlen) {}
    // Econserver 不重写start(), 直接服用Server::start()
    std::string handle(const std::string& url) const override {
        // 如果 url.size() > m_max_len，用 url.substr(0, m_max_len) 截断并拼 "...（已截断）"
        // 否则返回 "回显: " + url
        if(url.size() > m_max_len) {
            return url.substr(0, m_max_len) + "... (已截断)";
        } else return "回显" + url;
    }
};

class HealthChecker {
public:
    bool check(const Server& s) const {
        // 直接访问 Server 私有成员 m_name 和 m_port
        // 注意：uint16_t 上限本身就是 65535，写 s.m_port >= 1 即可，避免 -Wextra 报恒真警告
        return !s.m_name.empty() && s.m_port >= 1;
    }

    // 也可以提供一个检查并打印的方法（直接读 s.m_name），避免外部需要 getter
    bool check_and_report(const Server& s) const {
        bool ok = check(s);
        std::cout << s.m_name << " 健康检查：" << (ok ? "通过" : "失败") << "\n";
        return ok;
    }
};

// 第 3 步：外部函数
bool check_all(Server* servers[], int n) {
    HealthChecker checker;
    bool all_ok = true;
    for (int i = 0; i < n; ++i) {
        if (!checker.check_and_report(*servers[i])) {
            all_ok = false;
        }
    }
    return all_ok;
}

int main(void) {

   HttpServer http("HTTP-1", 8080, "/var/www");
   EchoServer echo("ECHO-1", 9000, 8);
   std::cout << http << "\n";
   Server* arr[2] = { &http, &echo };
   check_all(arr, 2);

    return 0;
}
