#include <iostream>
#include <string>

class Dish {
private:
    std::string name;
    double price;

public:
    Dish(std::string name, double price) : name(std::move(name)), price(price) {}

    // 关键：参数是 const Dish&，授权这个函数访问 Dish 的 private 成员
    friend double calcTotalPrice(const Dish& d1, const Dish& d2);
};

// 类外定义：不写 friend，也不写 Dish::
double calcTotalPrice(const Dish& d1, const Dish& d2) {
    return d1.price + d2.price;
}

int main(void) {
    Dish d1("宫保鸡丁", 38.5);
    Dish d2("鱼香肉丝", 32.0);

    double total = calcTotalPrice(d1, d2);
    std::cout << "两道菜总价: " << total << std::endl;

    return 0;
}
