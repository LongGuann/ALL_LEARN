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
    std::string buf;
public:

    explicit Packet(const std::string& s) : buf(s) {
        std::cout << "[构造-拷贝string]\n";
    }

    // std::move(x) 的真相：
    //  它不做任何内存移动！
    //  本质就是一个 static_cast<T&&>(x) 强制类型转换，
    //  相当于给左值贴个标签：“这玩意我不要了，你把它当右值抢走吧”。
    //  真正干活的是后面的移动构造 / 移动赋值。
    explicit Packet(std::string&& s) noexcept : buf(std::move(s)) {
        std::cout << "[构造-移动string]\n";
    }
    ~Packet() {}
    void print() const { std::cout << "文本报文: " << buf <<  '\n'; }
};

int main() {

    /*
     *  高并发服务器中的大量报文拷贝会创建多个报文对象后深度拷贝数据, 产生了大量的中间资源
     *  导致性能下降
     *
     *  移动成员标记noexcept对扩容的影响?? 
     *      只有当类的移动构造函数声明为 noexcept 时，扩容才会优先使用移动构造；
     *      否则只要类支持拷贝，就会退化回开销更高的拷贝构造。
     *  移动构造过程中如果中途抛出异常, 原数据已经做出了修改, 导致无法恢复数据, vector通过
     *  内部的move_if_noexcept判断只有当类的移动构造被声明为noexcept时, 扩容才会优先移动
     *
     *  noexcept 字面意思 no except --> 不 抛出异常, 
     *      写在函数参数列表后面，表示承诺这个函数执行时绝不会向外抛出异常
     *      作用: 触发标准库的高性能路径
     *            编译器知道他不抛出异常, 省略异常回滚, 执行更快,体积更小
     *      哪些函数应该用该关键词修饰?
     *          移动构造, 移动赋值, swap, 简单的getter
     * */

    std::string big_data(10000, 'x');
    Packet<std::string> p1(big_data);            // 预期：拷贝
    Packet<std::string> p2(std::move(big_data)); // 预期：移动

    return 0;
}

