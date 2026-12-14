#include <cstdint>
#include <cstdio>
#include <cstring>
#include <exception>
#include <iostream>
#include <cerrno>
#include <cstdint>
#include <string>
#include <sys/socket.h>
#include <netinet/in.h>
#include <arpa/inet.h>
#include <unistd.h>

// 自定义TCP异常基类
class TcpException : public std::exception {
public:
    TcpException(const std::string& msg, int err_code = 0) 
        : err_code_(err_code),
          full_msg_(err_code != 0 ? msg + " (errno=" + std::to_string(err_code) + ": " + strerror(err_code) + ")" : msg) {}

    const char* what() const noexcept override {
        return full_msg_.c_str();
    }

    int err_code() const noexcept { return err_code_; }
private:
    int err_code_;
    std::string full_msg_;
};

// 细分异常1: 地址或端口非法
class InvalidAddressException : public TcpException {
public:
    using TcpException::TcpException;
};

// 细分异常2: 创建socket失败
class SocketCreateException: public TcpException {
public:
    using TcpException::TcpException;
};

// 细分异常 3：connect 连接失败
class ConnectFailedException : public TcpException {
public:
    using TcpException::TcpException;
};

// Tcp网络连接类
class TcpConnection {
private: 
    int fd_ = -1;

public:
    TcpConnection() = default;
    ~TcpConnection() { close(); }
    
    //禁止copy
    TcpConnection(const TcpConnection&) = delete;
    TcpConnection& operator=(const TcpConnection&) = delete;

    // 建立TCP连接
    void connect(const std::string& ip, std::uint16_t port) {
    // 清理已有连接
    close();

    // 检查参数合法性
    if(ip.empty() || port == 0) {
        throw InvalidAddressException("invalid ip or port: ip=\"" + ip + "\", port=" + std::to_string(port));
    }

    // 建立服务,解析IP
    sockaddr_in sock_addr{};
    sock_addr.sin_family = AF_INET;
    sock_addr.sin_port = ::htons(port);

    int pton_ret = ::inet_pton(AF_INET, ip.c_str(), &sock_addr.sin_addr);
    if(pton_ret == 0) 
        throw InvalidAddressException("invalid Ipv4 format: " + ip);
    else if (pton_ret < 0) 
        throw InvalidAddressException("inet_pton failed", errno);

    fd_ = ::socket(AF_INET, SOCK_STREAM, 0);
    if(fd_ < 0) 
        throw SocketCreateException("socket creat failed", errno);

    // 发起连接
    if(::connect(fd_, reinterpret_cast<sockaddr*>(&sock_addr), sizeof(sock_addr)) < 0) {
        // 保存errno 
        int save_errno = errno;
        close();    // 连接失败则关闭创建的fd文件
        throw ConnectFailedException(
                "connect to " + ip + ":" + std::to_string(port) + "failed", save_errno);
    }

            std::cout << "[TcpConnection] connected to " << ip << ":" << port
                  << " (fd=" << fd_ << ")\n";
    }
    void close() noexcept {
        if(fd_ >= 0) {
            ::close(fd_);
             std::cout << "[TcpConnection] closed fd=" << fd_ << '\n';
             fd_ = -1;
        }
    }
};

// 测试捕获
void test_connect(const std::string& ip, std::uint16_t port) {
    std::cout << "\n--- Testing " << ip << ":" << port << " ---\n";
    TcpConnection conn;
    try {
        conn.connect(ip, port);
    } catch (const InvalidAddressException& e) {
        std::cerr << "[捕获-地址异常] " << e.what() << '\n';
    } catch (const SocketCreateException& e) {
        std::cerr << "[捕获-创建套接字异常] " << e.what() << '\n';
    } catch (const ConnectFailedException& e) {
        std::cerr << "[捕获-连接失败异常] " << e.what() << " | code=" << e.err_code() << '\n';
    } catch (const TcpException& e) {
        // 捕获其他未单独列出的 TcpException 派生类
        std::cerr << "[捕获-其他TCP异常] " << e.what() << '\n';
    } catch (const std::exception& e) {
        std::cerr << "[捕获-标准异常] " << e.what() << '\n';
    }
}

int main() {
    test_connect("", 8080);            // 1. 空 IP -> InvalidAddressException
    test_connect("127.0.0.1", 0);      // 2. 端口为 0 -> InvalidAddressException
    test_connect("999.999.1.1", 8080); // 3. 非法 IP 格式 -> InvalidAddressException
    test_connect("127.0.0.1", 19999);  // 4. 目标端口未监听 -> ConnectFailedException (Connection refused)

    return 0;
}
