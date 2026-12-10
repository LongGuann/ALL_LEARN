#include "session.h"

#include <cctype>
#include <cerrno>
#include <iostream>
#include <iterator>
#include <ostream>
#include <string>
#include <sys/types.h>
#include <unistd.h>
#include <utility>

// ===================== Session =====================

Session::~Session() = default;

// ===================== EchoSession =====================

EchoSession::EchoSession(int fd, std::string peer)
    : Session(fd, std::move(peer)) {}

EchoSession::~EchoSession() {
    std::cout << "[" << typeName() << " " << peer() << "] destroyed\n";
}

void EchoSession::onReadable() {
    // TODO:
    // 1. char buf[1024]; ssize_t n = ::read(fd_, buf, sizeof(buf));
    // 2. n > 0 : in_.append(buf, n);
    //            打印 "[EchoSession ip:port] read N bytes"
    // 3. n == 0: 对端关闭连接 -> closed_ = true;
    // 4. n < 0 : 若 errno != EINTR -> closed_ = true;
    char buf[1024];
    ssize_t n = ::read(fd_, buf, sizeof(buf));
    if(n > 0) {
        in_.append(buf, n);
        std::cout << "[" << typeName() << " " << peer() << "] read " << n << " bytes\n";
    } else if(n == 0) {
        closed_ = true;
    } else {
        if(errno != EINTR) 
            closed_ = true;
    }
}

std::string EchoSession::onWritable() {
    // TODO: 取出 in_ 并清空 in_，原样返回
    std::string tmp = std::move(in_);
    in_.clear();
    return tmp;
}

bool EchoSession::closed() const {
    return closed_;
}

const char* EchoSession::typeName() const {
    return "EchoSession";
}

// ===================== UpperSession =====================

UpperSession::UpperSession(int fd, std::string peer)
    : Session(fd, std::move(peer)) {}

UpperSession::~UpperSession() {
    std::cout << "[" << typeName() << " " << peer() << "] destroyed\n";
}

void UpperSession::onReadable() {
    // TODO: 同 EchoSession，读取数据存入 in_ 并按 "[UpperSession ip:port] read N bytes" 打印日志
    char buf[1024];
    ssize_t n = ::read(fd_, buf, sizeof(buf));
    if (n > 0) {
        in_.append(buf, n);
        std::cout << "[" << typeName() << " " << peer() << "] read " << n << " bytes\n";
    } else if (n == 0) {
        closed_ = true;
    } else {
        if (errno != EINTR) {
            closed_ = true;
        }
    }
}

std::string UpperSession::onWritable() {
    // TODO: 取出 in_ 并清空，把每个字符转为大写（std::toupper(static_cast<unsigned char>(c))）后返回
    std::string tmp = std::move(in_);
    in_.clear();
    for (char& c : tmp)
        c = static_cast<char>(std::toupper(static_cast<unsigned char>(c)));
    return tmp;
}

bool UpperSession::closed() const {
    return closed_;
}

const char* UpperSession::typeName() const {
    return "UpperSession";
}
