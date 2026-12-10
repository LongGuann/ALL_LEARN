/*
 *  简答1:
 *      this 指针不在对象内存里面，完全不占对象的 sizeof 大小,它是编译器在调用非静态成员函数时，作为第一个隐式形参通过寄存器（如 x86-64 下的 rdi）或栈临时传入的
 *      conn.set_fd(5) :: --> TcpConnection::set_fd(&conn, 5);
 *      
 *  简答2:
 *      if(this == &other) 这句话是判断this所指向的地址和other是否相同, 如果不加这一句先删除后拷贝, 可能导致自删后内存地址遗失, 造成错误
 *
 * */


#include <iostream>
#include <cstring>
#include <ostream>
#include <type_traits>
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
    TcpConnection() = default;
    TcpConnection(int fd, const TcpAddress& addr)
        : m_fd(fd), m_peer_addr(addr), m_is_valid(fd >= 0) {}

    TcpConnection(const TcpConnection&) = delete;
    TcpConnection& operator=(const TcpConnection&) = delete;

    TcpConnection& set_fd(int m_fd) {
        this->m_fd = m_fd;
        std::cout << "[set_fd] this = " << this << std::endl;
        return *this;
    }

    TcpConnection& set_valid(bool m_is_valid) {
        this->m_is_valid = m_is_valid;
        return *this;
    }

    int get_fd() const { return m_fd; }
    bool is_valid() const { return m_is_valid; }

    // 附加小实验 —— 静态成员函数中尝试使用 this
    // src/098_HomeWork_3.cpp: In static member function ‘static void TcpConnection::test_static()’:
    // src/098_HomeWork_3.cpp:52:22: error: ‘this’ is unavailable for static member functions
    static void test_static() {
        // std::cout << this << std::endl;
    }
};

int main(void) {

    TcpConnection c1;
    TcpConnection c2;
    std::cout << &c1 << std::endl;
    std::cout << &c2 << std::endl;
    c1.set_fd(3);
    c2.set_fd(4);

    TcpConnection conn;
    conn.set_fd(5).set_valid(true);
    std::cout << conn.get_fd() << std::endl;
    return 0;
}
