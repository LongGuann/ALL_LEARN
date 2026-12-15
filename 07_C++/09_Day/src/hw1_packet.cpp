#include <iostream>
#include <cstdint>
#include <string>
#include <utility>

template <typename T>
class Packet {
    T data;

public:
    explicit Packet(T d) : data(std::move(d)) {}
    void print() const { std::cout << "通用数据包, 内容: " << data << '\n'; }
};

// 偏特化
template <>
class Packet<std::string> {
    std::string data;
public:
    explicit Packet(std::string d) : data(std::move(d)) {}
    void print() const { std::cout << "文本报文: " << data <<  '\n'; }
};

// 全特化
template<> 
class Packet<uint32_t> {
    uint32_t data;

public:
    explicit Packet(uint32_t d) : data(d) {} 
    void print() const { std::cout << "控制指令, cmd = " << data << '\n'; }
};

/*
 *  在网络框架中, 使用模板特化区分不同报文可以更好的进行报文管理, 通过统一的主模板进行不同类型的特征区分,
 *
 * */

int main() {
    Packet<double> p1 {3.14};
    Packet<std::string> p2 {"login"};
    Packet<uint32_t> p3 {1001};

    p1.print();
    p2.print();
    p3.print();
    return 0;
}

