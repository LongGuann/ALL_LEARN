#include <iostream>

/*
 *  在网络服务器中, 有一个基类Server(有缓冲区成员变量)
 *                  有多个派生类(TcpServer[有字节流缓冲区成员变量], 
 *                               UdpServer[有数据包缓冲区成员变量],)
 *  分别在构造函数中申请资源 || 在构析函数中释放资源
 *  使用虚析构函数实现基类以及派生类的资源申请和释放的闭环操作
 * */

// 基类 --> 有缓冲区成员变量
class Server {
private:
    char *buf;

public:
    Server() {
        buf = new char[100];
        std::cout << "[Server] 申请基类缓冲区\n";
    }
    virtual  ~Server() {
        delete [] buf;
        std::cout << "[Server] 删除基类缓冲区\n";
    }
};

// 派生类TcpServer --> 有字节流缓冲区成员变量
class TcpServer : public Server {
public:
    TcpServer() {
        // 申请字节流缓冲区堆空间
        bit_buf = new char [100];
        std::cout << "[TcpServer] 申请字节流缓冲区\n";
    }
    ~TcpServer() {
        // 释放申请的资源
        delete [] bit_buf;
        std::cout << "[TcpServer] 释放字节流缓冲区\n";
    }

private:
    char *bit_buf;
};

// 派生类UdpServer --> 有数据包缓冲区成员变量
class UdpServer : public Server {
public: 
    UdpServer() {
        // 申请数据包缓冲区堆空间
        pack_buf = new char [100];
        std::cout << "[UdpServer] 申请数据包缓冲区\n";
    }
    ~UdpServer() {
        delete [] pack_buf;
        std::cout << "[UdpServer] 释放数据包缓冲区\n";
    }

private:
    char *pack_buf;
};

int main(void) {
    Server* s1 = new TcpServer();
    Server* s2 = new UdpServer();

    delete s1; // 预期输出：先释放 TcpServer，再释放 Server
    delete s2; // 预期输出：先释放 UdpServer，再释放 Server
    return 0;
    return 0;
}
