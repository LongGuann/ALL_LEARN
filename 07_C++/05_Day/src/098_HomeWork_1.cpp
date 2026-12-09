#include <cstddef>
#include <iostream>
#include <ostream>
#include <string>
#include <cstdint>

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
};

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

void run_all(Server* servers[], int n) {
    for(int i = 0; i < n; ++i) {
        servers[i]->start();
        std::string str = servers[i]->handle("/index.html");
        std::cout << str << std::endl;
    }
}

int main(void) {
    HttpServer http("Http-1", 8080, "/var/www");
    EchoServer echo("Echo-1", 9000, 8);
    Server* arr[2] = { &http, &echo };
    run_all(arr, 2);
    Server copy = http;

    /*
     *  为什么copy.handle(..) 和 http.handle(...) 不一样
     *  Base can't 处理请求 :/index.html请求失败
     *  GET/index.html--> 返回 /var/www/index.html
     *
     *  因为copy到的副本相当于在基类中调用了handle, 而不是在派生类中 http则明确表明其是派生类的成员
     *
     *  Server copy = http; 发生了对象切片（Object Slicing）：
     *      按值拷贝只会拷贝基类部分（m_doc_root 被切掉），
     *      copy 本身的动态类型和虚函数表指针（vptr）都是 Server，因此不会触发多态；
     *      只有通过基类指针或引用才能保留派生类的多态行为
     * */
    std::cout << copy.handle("/index.html") << std::endl;

    std::cout << http.handle("/index.html") << std::endl;
    return 0;
}
