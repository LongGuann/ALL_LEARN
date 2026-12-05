#include <algorithm>
#include <iostream>

using namespace std;

class Vector {
private:
    double* elem;   // 指向堆上动态数组的指针
    int sz;         // 元素个数
public:
    // TODO 1: 构造函数（使用成员初始化列表）
    Vector(int s) : elem{new double[s]{}}, sz{s} {}
    // TODO 2: (可选加分) 析构函数，释放 elem
    ~Vector() {
        delete[] elem;
    }
    // TODO 3: operator[]，支持读写元素
    double& operator[](int i) {
        return elem[i];
    }
    // TODO 4: size() const，返回元素数量
    int size() const {
        return sz;
    }
};

int main(void) {
    Vector v(5);
    for(int i = 0; i < v.size(); ++i) {
        v[i] = i + 1.5;
    }
    double sum = 0.0;
    for(int i = 0; i < v.size(); ++i) {
        sum += v[i];
    }
    cout << sum << endl;

    Vector& rv = v;     // rv是v的引用
    Vector* pv = &v;     // pv是指向v的指针(存放v的地址)

    cout << "对象访问: " << v.size() << endl;
    cout << "引用访问: " << rv.size() << endl;
    cout << "指针访问: " << pv->size() << endl;
    
    Vector v2(10000);
    cout << v2.size() << endl;
    return 0;
}
