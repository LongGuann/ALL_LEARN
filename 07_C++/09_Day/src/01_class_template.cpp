#include <cstdlib>
#include <iostream>

using namespace std;

// 1. 定义具体的食物/饮料类型
struct Burger  { static constexpr const char* name = "汉堡"; };
struct Pizza   { static constexpr const char* name = "披萨"; };
struct Cola    { static constexpr const char* name = "可乐"; };
struct MilkTea { static constexpr const char* name = "奶茶"; };

template <typename T, typename U>
class Order {
private:
   T food_;
   U drink_;
public:
    void print() const {
        cout << "普通套餐: " << T::name << ", " << U::name << endl;
    }
};

template <typename U>
class Order<Burger, U> {
public:
    void print() const {
        cout << "汉堡套餐: " << U::name << endl;
    }

};

template<>
class Order<Burger, Cola> {
public:
    void print() const {
        cout << "经典套餐: 汉堡, 可乐" << endl;
    }
};

int main() {
    Order<Pizza, Cola> o1;
    o1.print();
    Order<Burger, MilkTea> o2;
    o2.print();
    Order<Burger, Cola> o3;
    o3.print();
    return 0;
}

