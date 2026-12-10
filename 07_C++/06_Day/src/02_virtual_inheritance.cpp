#include <iostream>
#include <ostream>
#include <pthread.h>
#include <string>
#include <vector>

class MenuItem {
protected:
    std::string name_;
    double price_;

public:
    MenuItem(std::string name, double price) 
        : name_(name), price_(price) {
            std::cout << "[MenuItem] 构造: " << name_ << "\n";
        }
    virtual ~MenuItem() = default;
};

class HotFood : virtual public MenuItem {
protected:
    int hotLevel_;

public:
    HotFood(std::string name, double price, int hotLevel)
        : MenuItem(name, price), hotLevel_(hotLevel) {
            std::cout << "[HotFood] 构造, 热度: " << hotLevel << "\n";
        }

};

class ColdFood : virtual public MenuItem {
protected:
    int coldLevel_;

public:
    ColdFood(std::string name, double price, int coldLevel)
        :MenuItem(name, price), coldLevel_(coldLevel) {
            std::cout << "[ColdFood] 构造, 冷度: " << coldLevel << "\n";
        }
};

class MixedPlatter : public HotFood, public ColdFood {
public:
    MixedPlatter(std::string name, double price, int hotLevel, int coldLevel)
        : MenuItem(name, price), // 最底层派生类直接负责初始化虚基类！
          HotFood("", 0.0, hotLevel),
          ColdFood("", 0.0, coldLevel) {
        // TODO: 打印日志
            std::cout << "[MixedPlatter] 构造: " << name << " " << hotLevel << " " << coldLevel <<" price: " << price << "\n";
    }

    void show() const {
        // TODO: 直接访问 name_, price_ 及各自特有成员并输出
    std::cout << name_ << price_ << " " << coldLevel_ << " " << hotLevel_ << "\n";
    }
};

int main(void) {
    MixedPlatter mixedPlatter("Cold and Hot", 888, 4, 2);
    mixedPlatter.show();
    return 0;
}
