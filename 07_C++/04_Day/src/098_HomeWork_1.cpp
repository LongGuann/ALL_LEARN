/*
 *  实验一:
 *      在const成员函数内修改成员, 会导致在本行报错, 因为试图修改了不能修改的内容, 这是一个只读的变量内容
 *
 *  实验二:
 *      很明显不能编译通过, c.is_valid() and c.get_peer_addr() 是能够正常通过的, 我们自定的无const修饰的内容会产生报错, 原因应该是与this指针有关系, 实际上是因为我们的c是由const修饰的, 此时引入了一个非const修饰的内容, 可能会产生安全性问题, 修改了系统不允许修改的内容
 *     passing 'const TcpConnection' as 'this' argument discards qualifiers
 *
 *  拓展1: 
 *      在构造体函数中赋值会提示修改不被允许的内容
 *
 *  简答1:
 *      const 成员函数中, 隐式指针类型为const TcpConnection* const this 对象内容变为只读
 *          普通成员函数中, 隐式this指针类型为: TcpConncetion *const this(指针指向不可改变, 内容可以)
 *      const 成员函数内部, 可以修改类的静态成员, 只要该static成员本是没有const修饰
 *
 * */


#include <cstdint>
#include <iostream>
#include <string>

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
    // 拓展选做：
    const int m_conn_id;

public:
    // 构造函数（使用初始化列表初始化 m_fd, m_peer_addr, m_is_valid；拓展选做加上 m_conn_id）
    TcpConnection(int fd, const TcpAddress& addr, const int conn_id) 
        : m_fd(fd), m_peer_addr(addr), m_is_valid(fd >= 0), m_conn_id(conn_id){}
    // 标记为 const 的查询函数
    bool is_valid() const {
        // m_is_valid = false;    
        return m_is_valid;
    }
    TcpAddress get_peer_addr() const {
        return m_peer_addr;
    }

    // 非 const 成员函数，用于重置连接状态（如 m_fd = -1; m_is_valid = false;）
    void reset() {
        m_fd = -1;
        m_is_valid = false;
    }
};


int main(void) {
    const TcpConnection c(3, TcpAddress("127.0.0.1", 8888), 0);
    c.is_valid();
    c.get_peer_addr();
    return 0;
}
