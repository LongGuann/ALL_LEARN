#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <iostream>
#include <iterator>
#include <ostream>
#include <string>
// Linux 网络编程头文件
#include <sys/socket.h>
#include <netinet/in.h>
#include <arpa/inet.h>
#include <unistd.h>

// 使用引用交换两数值
void swap_number(int &number_first, int &number_second) {
    using namespace std;
    cout << "swap_before: " << endl;
    cout << "Number_first: " << number_first << endl;
    cout << "Number_second: " << number_second << endl;
    
    int temp = number_first;
    number_first = number_second;
    number_second = temp;
    
    cout << "swap_after: " << endl;
    cout << "Number_first: " << number_first << endl;
    cout << "Number_second: " << number_second << endl;
}

// 通过引用参数修改菜品价格
void revise_vet_price(double &before_price, double after_price) {
    using namespace std;
    cout << "before_price: " << before_price << endl;

    before_price = after_price;

    cout << "after_price: " << before_price << endl;
}

int add(const int a, const int b) {
    return a + b;
}

int add(const int a, const int b, const int c) {
    return a + b + c;
}

// 设计多个名为addTOORder的重载函数, 分别实现
// 1. 添加单个菜品
// 2. 添加带数量的菜品
// 3. 添加带数量和备注的菜品

void addToOrder(const std::string &name, const int value, const std::string &remark) {
    using namespace std;
    cout << name << value << remark << endl;
}

void addToOrder(const std::string &name, const int value) {
    using namespace std;
    cout << name << value << endl;
}

void addToOrder(const std::string &name) {
    using namespace std;
    cout << name <<endl;
}

// 设计一个套接字类Socket, 创建对象实现TCP网络服务器基础功能
class Socket {
    private:
        std::string ip_server = 192.168.171.28;
        int port_server = 8888;
        int server_fd = -1;
        int client_fd = -1;

    public:
        bool creat_socket() {
            server_fd = ::socket(AF_INET, SOCK_STREAM, 0);
            if(server_fd < 0) {
                std::cerr << "creat socket is failed" << std::endl;
                return false;
            }
            std::cout << "creat socket success , server_fd: " << server_fd << std::endl;
            return true;
        }

        bool bind_addr(const std::string &ip, int port) {
            ip_server = ip;
            port_server = port;

            sockaddr_in socket_addr;
            socket_addr.sin_family = AF_INET;
            socket_addr.sin_port = port_server;
            socket_addr.sin_addr.s_addr = inet_addr(ip_server);

            if(bind(server_fd. (struct sockaddr*)&server_fd, sizeof(server_fd)) == -1) {
                perror("bind");
                close(server_fd);
                exit(EXIT_FAILURE);
            }
            return true;
        }

        bool listen_socket() {
            if(listen(server_fd, 128) < 0) return false;

            std::cout << "listen_socket" << ip_server << port_server << std::endl;
            return true;
        }

        bool accept_client() {
            sockaddr_in client_addr;
            socklen_t client_len = sizeof(client_addr);

            std::cout << "wait client_ .." << std::endl;

            client_fd = accept(server_fd, (struct sockaddr*)&client_addr, &client_len);
            if(client_fd < 0) {
                std::cerr << "accept client is failed" << std::endl;
                return false;
            }
            std::cout << "client accept success" << std::endl;
        }

           // 额外补充：关闭套接字，释放资源
    void close_socket() {
        if (client_fd >= 0) {
            ::close(client_fd);
            client_fd = -1;
        }
        if (server_fd >= 0) {
            ::close(server_fd);
            server_fd = -1;
        }
        std::cout << "套接字已关闭。" << std::endl;
    } 

};

int main(void) {
    // int first = 10, second = 20;
    ////  swap_number(first, second);

    // 主函数中创建一个菜品价格变量, 显示调用函数前后的价格
    // double price = 2.4;
    // revise_vet_price(price, 4.2);
    // std::cout << add(1,2) << std::endl;
    // std::cout << add(1,2,3) << std::endl;

    // addToOrder("[Test_name1] ", 1, " [Test_remark]");
    // addToOrder("[Test_name2] ", 2);
    // addToOrder("[Test_name3] ");
    // Linux 网络编程头文件
    // 创建 Socket 对象，按步骤调用行为
    Socket server;

    if (!server.creat_socket()) {
        return 1;
    }
    if (!server.bind_addr("127.0.0.1", 8080)) {
        server.close_socket();
        return 1;
    }
    if (!server.listen_socket()) {
        server.close_socket();
        return 1;
    }
    if (server.accept_client()) {
        // 这里以后可以扩展收发数据（recv / send）
    }

    server.close_socket();
    return 0;
    return 0;
}
