#include <exception>
#include <iostream>
#include <cstdint>
#include <ostream>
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
    explicit operator int() const {
        try {
            size_t pos = 0;
            int val = std::stoi(data, &pos);
            return (pos == data.size()) ? val : 0; 
        } catch (const std::exception&) { return 0; }
    }
    void print() const { std::cout << "文本报文: " << data <<  '\n'; }
};

int main() {
    Packet<std::string> pkt{"888"};
    int id = static_cast<int>(pkt);
    std::cout << "转换后的指令: " << id << std::endl;

    return 0;
}

