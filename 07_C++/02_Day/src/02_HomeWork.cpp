#include <asm-generic/socket.h>
#include <climits>
#include <cstddef>
#include <cstdint>
#include <iostream>
#include <ostream>
#include <string>
#include <cstring>
#include <strstream>
#include <sys/types.h>
#include <unistd.h>
#include <sys/socket.h>
#include <netinet/in.h>
#include <arpa/inet.h>
#include <cerrno>

// 1. 引用 + 类: 地址类的引用传参
class TcpAddress {
    // 私有成员
    private:
        std::string m_ip = "0.0.0.0";
        uint16_t m_port = 0;
    // 共有基础方法
    public:
        // 设置IP
        void set_ip(const std::string& ip) {
            m_ip = ip;
        }
        // 设置端口
        void set_port(uint16_t port) {
            m_port = port;
        }
        // 安全获取IP
        std::string get_ip() const {
            return m_ip;
        } 
        // 安全获取端口
        uint16_t get_port() const {
            return m_port;
        }
        // 2. 缺省参数 + 类
        // 新增带缺省参数
        
        // 传端口
        void set_default(uint16_t port) {
            m_ip = "0.0.0.0";
            m_port = port;
        }  
        // 传IP+端口
        void set_default(const std::string& ip = "0.0.0.0", uint16_t port = 8080) {
            m_ip = ip;
            m_port = port;
        }
        // 补充两个字符串处理成员函数
        // 1. 返回IP:端口格式的字符串, 用于连接日志打印
        std::string to_string() const {
            return m_ip + ":" + std::to_string(m_port);
        }
        // 2. 判断当前IP是否是本地回环地址(127.0.0.1)
        bool is_loopback() const {
            return m_ip == "127.0.0.1";
        }
};

// 封装一个TCPSocket套接字基础类
class TcpSocket {
    private:
        // 接受套接字文件
        int m_socket_fd = -1;
        // 存储最近一次错误信息
        std::string m_err_msg;
    public:
        // 设置套接字文件描述符
        void set_socket_fd(int fd) {
            m_socket_fd = fd;
        }
        // 获取套接字fd
        int get_socket_fd() const {
            return m_socket_fd;
        }
        // 发送字符数组类型数据
        ssize_t send_data(const char *data, size_t len) {
            if(m_socket_fd < 0 || data == nullptr) return -1;
            if(len == 0) return 0;
            return ::write(m_socket_fd, data, len);
        }
        // 发送string类型数据
        ssize_t send_data(const std::string& data) {
            return send_data(data.data(), data.size());    
        }

        // 创建TCP套接字, 失败保存错误信息并返回false
        bool create_tcp() {
            if(m_socket_fd >= 0) {
                ::close(m_socket_fd);
            }
            m_socket_fd = socket(AF_INET, SOCK_STREAM, 0);
            if(m_socket_fd < 0) {
                m_err_msg = std::string("socket create filed: ") + strerror(errno);
                return false;
            }
            m_err_msg.clear();
            std::cout << "socket_fd create success" << std::endl;
            return true;
        }
        // 手动关闭套接字
        void close_socket_fd() {
            if(m_socket_fd >= 0)
                ::close(m_socket_fd);
            m_socket_fd = -1;
        }

        // 获取最新的错误信息
        std::string get_last_error() const {
            return m_err_msg;
        }
};

// 封装TcpListener TCP监听服务类
// 私有成员 监听套接字文件--> m_listen_fd
//          监听地址
//          错误信息
//          监听队列长度
// 共有方法 初始化监听 --> bool init(port, ip, backlog)
//          启动监听 -->   bool start()
//          接受新连接 --> int accept_client(client_addr)
//          发送响应: 函数重载 send_to_client(client_fd, resp); // 支持char* 和string两种方法
class TcpListener {
    private:
        int m_listen_fd = -1;
        TcpAddress m_addr;
        std::string m_err_msg;
        int m_backlog = 128;
    public:
        bool init(uint16_t port = 8080, const std::string& ip = "0.0.0.0", int backlog = 128) {
            if(ip.empty()) {
                m_err_msg = "init failed: ip is empty";
                return false;
            }
            if(backlog < 0) {
                m_err_msg = "init failed: invalid backlog";
                return false;
            }
            m_addr.set_port(port);
            m_addr.set_ip(ip);
            m_backlog = backlog;
            m_err_msg.clear();
            return true;
        }
        // 启动监听, 创建套接字, 绑定, --> 监听, 失败返回并报错
        bool start() {
            if(m_listen_fd >= 0) {
                stop();     // 防止重复启动泄漏fd
            }

            // 创建套接字
            m_listen_fd = ::socket(AF_INET, SOCK_STREAM, 0);
            if(m_listen_fd < 0) {
                m_err_msg = std::string("socket failed: ") + std::strerror(errno);
                return false;
            }
            
            // 端口复用
            int opt = 1;
            ::setsockopt(m_listen_fd, SOL_SOCKET, SO_REUSEADDR, &opt, sizeof(opt));

            // 绑定地址和端口
            sockaddr_in addr;
            addr.sin_family = AF_INET;
            addr.sin_port = htons(m_addr.get_port());
            if(::inet_pton(AF_INET, m_addr.get_ip().c_str(), &addr.sin_addr) <= 0) {
                m_err_msg = "bind failed: invalid ip " + m_addr.get_ip();
                stop();
                return false;
            }
            if(::bind(m_listen_fd, reinterpret_cast<sockaddr*>(&addr), sizeof(addr)) < 0) {
                m_err_msg = std::string("bind failed: ") + std::strerror(errno);
                stop();
                return false;
            }

            // 监听
            if(::listen(m_listen_fd, m_backlog) < 0) {
                m_err_msg = std::string("listen failed: ") + std::strerror(errno);
                stop();
                return false;
            }
            m_err_msg.clear();
            return true;
        }

        // 接受新连接
        int accept_client(TcpAddress& client_addr) {
            if(m_listen_fd < 0) {
                m_err_msg = "accept failed: listener not started";
                return -1;
            }
            sockaddr_in peer;
            socklen_t peer_len = sizeof(peer);
            int client_fd = ::accept(m_listen_fd, reinterpret_cast<sockaddr*>(&peer), &peer_len);
            if(client_fd < 0) {
                m_err_msg = std::string("accept failed: ") + std::strerror(errno);
                return -1;
            }

            char ip_buf[INET_ADDRSTRLEN] = {0};
            ::inet_ntop(AF_INET, &peer.sin_addr, ip_buf, sizeof(ip_buf));
            client_addr.set_ip(ip_buf);
            client_addr.set_port(ntohs(peer.sin_port));
            return client_fd;
        }

        // 发送响应
        ssize_t send_to_client(int client_fd, const char* resp) {
            if(client_fd < 0 || resp == nullptr) {
                m_err_msg = "send_to_client failed: invalid fd or null resp";
                return -1;
            }
            ssize_t n = ::write(client_fd, resp, std::strlen(resp));
            if(n < 0) {
                m_err_msg = std::string("write failed: ") + std::strerror(errno);
            }
            return n;
        }
        // 函数重载2
        ssize_t send_to_client(int client_fd, std::string& resp) {
            if(client_fd < 0) {
                m_err_msg = "send_to_client failed: invalid fd";
                return -1;
            }
            ssize_t n = ::write(client_fd, resp.data(), resp.size());
            if(n < 0) {
                m_err_msg = std::string("write failed: ") + std::strerror(errno);
            }
            return 0;
        }
        std::string get_listen_str() const {
            return m_addr.to_string();
        }
        std::string get_last_error() const {
            return m_err_msg;
        }
        void stop() {
            if(m_listen_fd >= 0) {
                ::close(m_listen_fd);
                m_listen_fd = -1;
            }
        }
};

// 外部函数
// 1. addr引用传递, 直接修改原对象, ip使用const引用, 只读 
void init_addr(TcpAddress& addr, const std::string&ip, uint16_t port) {
    addr.set_ip(ip);
    addr.set_port(port);
}
// 2. const 引用只读访问对象, 打印地址信息 
void print_addr(const TcpAddress& addr) {
    std::cout << "listen_address: " << addr.get_ip() << ":" << addr.get_port() << std::endl;
}

int main(void) {
    // Test_01
    std::cout << "Test_01" << std::endl;
    TcpAddress server_addr;
    init_addr(server_addr, "192.168.171.28", 8888);
    print_addr(server_addr);

    init_addr(server_addr, "192.168.171.29", 9999);
    print_addr(server_addr);

    // Test02
    std::cout << "Test_02" << std::endl;
    server_addr.set_default();
    print_addr(server_addr);

    server_addr.set_default(9090);
    print_addr(server_addr);

    server_addr.set_default("127.0.0.1", 8888);
    print_addr(server_addr);

    std::cout << "to_string: " << server_addr.to_string() << std::endl;
    std::cout << "is_loopback: " << server_addr.is_loopback() << std::endl;
    
    // Test_03
    TcpSocket sock;

    std::cout << "Test_03" << std::endl;

    // 1. 先测试未设置 fd 时的保护（应返回 -1）
    std::cout << "未设置fd发送结果: " << sock.send_data("test") << std::endl;

    // 2. 用标准输出 (fd = 1) 模拟 socket fd，方便直接观察 write 效果
    sock.set_socket_fd(STDOUT_FILENO);
    std::cout << "当前 fd = " << sock.get_socket_fd() << std::endl;

    // 3. 调用重载1：字符数组 + 长度
    const char buf[] = "HTTP/1.1 200 OK (char array)\n";
    ssize_t n1 = sock.send_data(buf, std::strlen(buf));
    std::cout << "重载1发送字节数: " << n1 << std::endl;

    // 4. 调用重载2：std::string
    std::string resp = "HTTP/1.1 200 OK (std::string)\n";
    ssize_t n2 = sock.send_data(resp);
    std::cout << "重载2发送字节数: " << n2 << std::endl;

    // 5. 直接传字符串字面量 -> 隐式转成 const std::string&，匹配重载2
    ssize_t n3 = sock.send_data("Hello literal!\n");
    std::cout << "字面量发送字节数: " << n3 << std::endl;

    // Test_04：测试生命周期与错误信息
    std::cout << "Test_04" << std::endl;
    TcpSocket tcp;

    // 未创建直接发数据 -> 触发错误并查看 get_last_error()
    if (tcp.send_data("hello") < 0) {
        std::cout << "捕获错误: " << tcp.get_last_error() << std::endl;
    }

    // 创建 -> 打印 fd -> 关闭 -> 验证 fd 已重置为 -1
    if (tcp.create_tcp()) {
        std::cout << "创建成功，fd = " << tcp.get_socket_fd() << std::endl;
        tcp.close_socket_fd();
        std::cout << "关闭后，fd = " << tcp.get_socket_fd() << std::endl;
    } else {
        std::cerr << "创建失败: " << tcp.get_last_error() << std::endl;
    }
    return 0;
}
