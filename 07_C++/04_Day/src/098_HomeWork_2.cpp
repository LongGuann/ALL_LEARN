/* 
 * Test 1:
 *      src/098_HomeWork_2.cpp:62:24: error: use of deleted function ‘TcpConnection::TcpConnection(const TcpConnection&)’
        62 |     TcpConnection c2 = c1;
           
 *  Test 2:
 *      src/098_HomeWork_2.cpp:74:20: error: use of deleted function ‘TcpConnection::TcpConnection(const TcpConnection&)’
         74 |     handle_by_value(c1);
 *
 *  简答1: 
 *      不应该用拷贝, 直接把地址交给另一个对象进行操作
 *  简答2:
 *      深拷贝是复制一份文件后将文件内容传递给新变量
 *      浅拷贝是只复制成员变量本身的值, 不复制底层资源 --> 两个对象共享同一份资源, 构析时发生double free/ close
 *      为什么TcpCinnection不适合深拷贝:
 *          因为这会产生一段全新的内存, 但是TCP建立的连接只有一条, 这个是无法复制的
 *  简答3:
 *      如果只禁用拷贝构造而不禁用拷贝赋值, 这在C++中并不安全
 *      只写TcpConnection(const TcpConnection&) = delete时, 编译器会自动生成默认的浅拷贝赋值运算符
 *      --> 导致资源泄漏 --> 假设c1 持有fd = 3, c3持有fd = 4, 当c3 = c1时, fd= 4会直接丢失, 不能释放
 *      --> 重复释放     --> 若c1 c3都持有fd = 3, 构析时两次关闭会对同一个fd进行操作
 *      拷贝构造和拷贝赋值应该成对禁用
 *      TcpConnection(const TcpConnection&) = delete;
 *      TcpConnection& opeartor = (const TcpConncetino&) = delete;
 * */



#include <iostream>
#include <string>
#include <cstdint>

class TcpAddress {
    private:
    std::string m_ip = "0.0.0.0";
    uint16_t m_port = 0;

    public:
    TcpAddress() = default;
    TcpAddress(const std::string& ip, uint16_t port)
        : m_ip(ip), m_port(port) {}

    std::string get_ip() const { return m_ip; }
    uint16_t get_port() const { return m_port; }
    std::string to_string() const { return m_ip + ":" + std::to_string(m_port); }
};

class TcpConnection {
private:
    int m_fd = -1;
    TcpAddress m_peer_addr;
    bool m_is_valid = false;

public:
    TcpConnection(int fd, const TcpAddress& addr)
        : m_fd(fd), m_peer_addr(addr), m_is_valid(fd >= 0) {}

    ~TcpConnection() {
        if (m_is_valid && m_fd >= 0) {
            std::cout << "[~TcpConnection] close fd=" << m_fd << std::endl;
            // 真实场景这里调用 ::close(m_fd);
            m_fd = -1;
            m_is_valid = false;
        }
    }

    // 使用 = delete 禁用拷贝构造函数
    TcpConnection(const TcpConnection&) = delete;

    bool is_valid() const { return m_is_valid; }
    TcpAddress get_peer_addr() const { return m_peer_addr; }
    void reset() {
        m_fd = -1;
        m_is_valid = false;
    }
};

// 测试用：值传递函数（会触发拷贝构造）
void handle_by_value(TcpConnection conn) {
    std::cout << conn.is_valid() << std::endl;
}

// 对照组：const 引用传递（不触发拷贝构造）
void handle_by_ref(const TcpConnection& conn) {
    std::cout << conn.is_valid() << std::endl;
}

int main(void) {
    TcpConnection c1(3, TcpAddress("127.0.0.1", 8888));
    // TcpConnection c2 = c1;
    // handle_by_value(c1);
    return 0;
}
