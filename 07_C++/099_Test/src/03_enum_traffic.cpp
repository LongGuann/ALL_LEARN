#include <iostream>
#include <ostream>

// 定义强枚举类型
enum class TrafficLight {
    Green,
    Yellow,
    Red
};

// 重载前置自增
TrafficLight& operator++(TrafficLight& t) {
    switch(t) {
        case TrafficLight::Green:  return t = TrafficLight::Yellow;
        case TrafficLight::Yellow: return t = TrafficLight::Red;
        case TrafficLight::Red:    return t = TrafficLight::Green;
    }
    return t;
}

// 后置自增
// C++ 语法规定: 参数列表新增一个无名int (占位哑元), 专门用来区分后置++
TrafficLight operator++(TrafficLight& t, int) {
    TrafficLight old = t;
    ++t;

    return old;
}

// 流输出运算符重载: 支持cout << light
std::ostream& operator << (std::ostream& os, TrafficLight t) {
    switch(t) {
        case TrafficLight::Green: os << "Green"; break; // 也可以直接写作 return os << "Green"
        case TrafficLight::Yellow: os << "Yellow"; break;
        case TrafficLight::Red: os << "Red"; break;
    }
    return os;
}

int main(void) {
    TrafficLight light = TrafficLight::Green;

    using namespace std;
    cout << "初始状态: " << light << endl;
    cout << "前置 ++light 返回: " << ++light << endl;

    TrafficLight old = light++;
    cout << "后置 light++ 返回旧值: " << old << ", 当前状态: " << light << endl;

    for(int i = 0; i < 3; ++i) {
        cout << light << endl;
        ++light;
    }

    return 0;
}
