#include <iostream>
#include <string>
#include <cstdint>

class TcpAddress {
private:
    std::string m_ip;
    uint16_t m_port = 0;

public:
    void set_ip(const std::string& ip) { m_ip = ip; }
    void set_port(uint16_t port) { m_port = port; }
    std::string get_ip() const { return m_ip; }
    uint16_t get_port() const { return m_port; }

    bool operator==(const TcpAddress& other) const {
        return m_ip == other.m_ip && m_port == other.m_port;
    }

    bool operator!=(const TcpAddress& other) const {
        return !(*this == other);
    }

    bool operator<(const TcpAddress& other) const {
        // 先比 m_ip，相同再比 m_port
        if (m_ip != other.m_ip) return m_ip < other.m_ip;
        return m_port < other.m_port;
    }

    friend std::ostream& operator<<(std::ostream& os, const TcpAddress& addr);
};
std::ostream& operator<<(std::ostream& os, const TcpAddress& addr) {
    return os << addr.m_ip << ":" << addr.m_port;
}

class Packet {
private:
    std::string m_data;
    uint32_t m_seq;

public:
    Packet(uint32_t seq = 0) : m_seq(seq) {}

    Packet& operator+=(const std::string& chunk) {
        m_data += chunk;
        return *this;  // 返回引用支持链式调用
    }

    char& operator[](int index) { return m_data[index]; }
    const char& operator[](int index) const { return m_data[index]; }

    int size() const { return static_cast<int>(m_data.size()); }
    const std::string& data() const { return m_data; }
};

// 亮点：因为 Packet 已有 public 的 data()，这里的 operator<< 根本不需要 friend！
std::ostream& operator<<(std::ostream& os, const Packet& p) {
    return os << p.data();
}

bool is_same_addr(const TcpAddress& a, const TcpAddress& b) { return a==b; }
void print_addr(const TcpAddress& addr) {
    std::cout << "监听地址: " << addr << "\n";
}



// 运算符重载
int main(void) {
    // 1. TcpAddress 比较与流输出自测
    TcpAddress a;
    a.set_ip("127.0.0.1");
    a.set_port(8080);

    TcpAddress b;
    b.set_ip("127.0.0.1");
    b.set_port(8080);

    TcpAddress c;
    c.set_ip("127.0.0.1");
    c.set_port(8081);

    std::cout << std::boolalpha;
    std::cout << "a == b: " << (a == b) << "\n";
    std::cout << "a != c: " << (a != c) << "\n";
    std::cout << "a < c : " << (a < c) << "\n";
    std::cout << "is_same_addr(a, b): " << is_same_addr(a, b) << "\n";
    print_addr(a);

    // 2. Packet += 与流输出自测
    Packet p;
    p += "GET";
    p += " /";
    std::cout << "Packet p: " << p << " (size=" << p.size() << ")\n";

    // 3. 非 const 下标可写自测
    p[0] = 'g';
    std::cout << "Modified p: " << p << "\n";

    // 4. const 下标只读自测
    const Packet cp = p;
    char ch = cp[0];
    std::cout << "cp[0] = " << ch << "\n";
    // cp[0] = 'x';  // 编译报错：const char& 只读，不能赋值

    return 0;
}
