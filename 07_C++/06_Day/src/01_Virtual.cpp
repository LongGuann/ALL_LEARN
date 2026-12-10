#include <iostream>
#include <ostream>
#include <string>

class IHandler {
public:
    virtual void handle(int fd, const std::string& msg) = 0;
    virtual std::string name() const = 0;
};

class EchoHandler : public IHandler {
public :
    void handle(int fd, const std::string& msg) override {
        std::cout << "[fd = "<< fd << "]ECHO: " << msg << std::endl;
    }
    std::string name() const override {
        return "Ok EchoHandler";
    }
};

class LoginHandler : public IHandler {
public :
    void handle(int fd, const std::string& msg) override {
        std::cout << "[fd = " << fd << "]ECHO: " << msg << std::endl;
    }
    std::string name() const override {
        return "Ok LoginHander";
    }

};

void run_all(IHandler* handler[], int n) {
    for(int i = 0; i < n; ++i) {
        std::cout << handler[i]->name() << std::endl;
        handler[i]->handle(1, "/srv/index.html");
    }
}

int main(void) {

    EchoHandler echo;
    LoginHandler login;
    IHandler* hs[2] = { &echo, &login };
    run_all(hs, 2);
    return 0;

} 
