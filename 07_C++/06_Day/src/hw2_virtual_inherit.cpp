#include <algorithm>
#include <iostream>
#include <ostream>
#include <string>
#include <cstdio>
#include <utility>

class Endpoint {
private:
    int fd_ = -1;
    std::string peer_;

public:
    Endpoint(int fd, std::string peer) 
        : fd_(fd), peer_(peer) {
            std::printf("[构造] Endpoint(fd=%d, peer=%s)\n", fd_, peer_.c_str());
        }
    virtual ~Endpoint() {
        std::cout << "[构析] ~Endpoint()\n";
    }
    int fd() const { return fd_; }
    const std::string& peer() const { return peer_; }

};

class Readable : virtual public Endpoint {
public:
    Readable(int fd, std::string peer) 
        : Endpoint(fd, std::move(peer)) {
            std::cout << "[构造] Readable()\n";
        }
    ~Readable() override {
        std::cout << "[构析] ~Readable()\n";
    } 
};

class Writeable : virtual public Endpoint {
public:
    Writeable(int fd, std::string peer) 
        : Endpoint(fd, std::move(peer)) {
            std::cout << "[构造] Writeable\n";
        }
    ~Writeable() override {
        std::cout << "[构析] ~Writeable\n";
    }
};

class DuplexSocket : public Readable, public Writeable {
public:
    DuplexSocket(int fd, std::string peer)
        : Endpoint(fd, std::move(peer)),    // 最底层派生类真正初始化虚基类
          Readable(-1, "ignored_r"),        // 故意传 -1，验证中间类初始化虚基类会被忽略
          Writeable(-2, "ignored_w") {
        std::printf("[构造] DuplexSocket\n");
    }
    ~DuplexSocket() override { std::printf("[析构] ~DuplexSocket\n"); }
};

int main(void) {
    Endpoint* e1 = new Readable(-1, "aaa");
    Endpoint* e2 = new Writeable(-2, "bbb");
    delete e1;
    delete e2;
    // Endpoint size: 48
    // Readable size: 56
    // Writable szie: 56
    // DuplexSocket size: 64
    // String size: 32
    // void* size: 8
    /*
     *  1. GCC/Clang（Itanium C++ ABI）里，
     *  多出来的 8 字节不是直接指向父类的指针，而是一个 虚函数表指针 vptr；
     *  虚基类的位置信息（vbase_offset，例如 Readable 中为 +8，DuplexSocket 中 Readable 路径为 +16、Writeable 路径为 +8）存放在这个 vptr 指向的 vtable 负偏移处（-24），通过查表算出虚基类地址。
     *
     *  2. 按顺序引用并构造, 由后到前构析
     *  虚基类永远最先构造（不管写在继承列表第几个），其次按声明顺序构造非虚基类，最后构造自身；析构严格逆序
     *
     *  3. 基类只是被引用而没有操作, 修改基类的值并不会影响独立的当前操作的子类的值
     *  构造 DuplexSocket 时，编译器会直接跳过 Readable(-1, ...) 和 Writeable(-2, ...) 对 Endpoint(...) 的初始化调用（防止共享虚基类被重复初始化两次），只执行最底层 DuplexSocket 里的 Endpoint(3, "1.2.3.4:80")。
一旦构造完成，整个 DuplexSocket 里只有一份 Endpoint，无论通过 Readable 还是 Writeable 修改 fd_，两边看到的都是同一块内存！
     *
     *  4. 我会选择菱形虚拟继承, 只使用一个Session& 节约空间
     *
     *  空间其实不省：虚拟继承给 HasHeartbeat 和 HasRateLimit 各加了一个 8 字节 vptr（共 +16 字节），而各自持有一个 Session& 引用（底层就是指针）同样也是 8 + 8 = 16 字节！
工程实战绝大多数会选「各自持有 Session&（组合优于继承）」：
语义（is-a vs has-a）：
    心跳和限速是附着在连接上的可插拔策略组件，而不是“连接本身是一种心跳”。
    避免类组合爆炸：如果以后再加个 HasCompression、HasTLS，用继承会爆出16 个组合子类；用组合则只需按需挂载，甚至能在运行时动态开关。
    更简单、无虚基类查表开销，也不会因为虚基类构造规则把初始化列表搞得很脆弱。
     * */
    std::cout << "Endpoint size: " << sizeof(Endpoint) << std::endl;
    std::cout << "Readable size: " << sizeof(Readable) << std::endl;
    std::cout << "Writable szie: " << sizeof(Writeable) << std::endl;
    std::cout << "DuplexSocket size: " << sizeof(DuplexSocket) << std::endl;
    std::cout << "String size: " << sizeof(std::string) << std::endl;
    std::cout << "void* size: " << sizeof(void*) << std::endl;

    DuplexSocket d(3, "1.2.3.4:80");
    std::cout << "d.fd() = " << d.fd() << "\n";
    return 0;
}

