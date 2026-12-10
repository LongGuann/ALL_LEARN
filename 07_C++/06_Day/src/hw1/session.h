#pragma once

#include <string>

class Session {
public:
    virtual ~Session();                        // 实现放在 session.cpp，方便第三题做纯虚析构实验
    virtual void onReadable() = 0;
    virtual std::string onWritable() = 0;      // 返回要写回客户端的数据
    virtual bool closed() const = 0;
    virtual const char* typeName() const = 0;

    int fd() const { return fd_; }
    const std::string& peer() const { return peer_; }

protected:
    Session(int fd, std::string peer) : fd_(fd), peer_(std::move(peer)) {}
    int fd_ = -1;
    std::string peer_;
};

class EchoSession : public Session {
public:
    EchoSession(int fd, std::string peer);
    ~EchoSession() override;

    void onReadable() override;
    std::string onWritable() override;
    bool closed() const override;
    const char* typeName() const override;

private:
    std::string in_;
    bool closed_ = false;
};

class UpperSession : public Session {
public:
    UpperSession(int fd, std::string peer);
    ~UpperSession() override;

    void onReadable() override;
    std::string onWritable() override;
    bool closed() const override;
    const char* typeName() const override;

private:
    std::string in_;
    bool closed_ = false;
};
