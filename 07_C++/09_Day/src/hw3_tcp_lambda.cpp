#include <iostream>
#include <string>

// template<typename Handle>
class TcpConn {

public:
    // 受到数据, 将报文数据传入匿名函数
    void onRead(const std::string& buf, auto handle) {
        handle(buf);
    }

};

int main () {

    TcpConn t1;
    t1.onRead("hello", [] (const std::string& msg) {
                std::cout << "报文内容: " << msg << '\n';
            });

    int fd = 5; // 需要外部变量fd , 按值捕获[fd]
    t1.onRead("login", [fd] (const std::string& msg) {
                std::cout << "连接号:" << fd << "，收到：" << msg << '\n';
            }); 

    fd = 6;
    t1.onRead("login", [fd] (const std::string& msg) {
                std::cout << "连接号:" << fd << "，收到：" << msg << '\n';
            });
    return 0;
}

