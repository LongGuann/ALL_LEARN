/*
智能指针 auto_ptr : 独占所有权

智能指针的使用步骤：
1. 包含头文件 <memory>
2. 定义智能指针

// 智能指针的语法格式：
// 智能指针类型 <指向的对象类型> 变量名(new 指向的对象类型);

3. 使用智能指针 （设置、获取）

智能指针的原理：
智能指针在底层封装了指针，并重载了*和->运算符，使得智能指针可以像普通指针一样使用。
智能指针在析构函数中自动释放内存，从而避免了内存泄漏的问题。
本质是在栈上的对象，当离开作用域时，自动调用析构函数释放内存。
*/

#include <iostream>
#include <memory>
#include <mutex>

using namespace std;

class Person {
private:
    int m_age;

public:
    Person() : m_age(0) { cout << "Person()\n"; }
    ~Person() { cout << "~Person()\n"; }
    void setAge(int age) { m_age = age; }
    int getAge() const { return m_age; }
};

int main() {
    // 1. 现代写法：推荐用 make_unique（也可以 unique_ptr<Person> p1(new Person());）
    //unique_ptr<Person> p1 = make_unique<Person>();
    unique_ptr<Person> p1(new Person());
    cout << p1->getAge() << endl;

    // 2. 禁止偷偷拷贝：下面这行直接【编译报错】，把隐患消灭在编译期！
    // unique_ptr<Person> p2 = p1;  //  Error: call to deleted copy constructor

    // 3. 想要转移所有权，必须显式写 std::move（明确提醒自己 p1 之后会变空）
    unique_ptr<Person> p2 = std::move(p1);

    if (p1 == nullptr) {
        cout << "p1 已经交出所有权，变成空指针了\n";
    }

    p2->setAge(10);
    cout << p2->getAge() << endl;

    return 0; // 离开作用域，p2 自动调用 ~Person() 释放内存
}
