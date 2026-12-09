#include <iostream>

using namespace std;

// Father --> base class
class Base {
public:
    int publicVal;
    void show() {
        cout << "show()\n";
        cout << "publicVal = " << publicVal << endl;
        cout << "protectedVal = " << protectedVal << endl;
        cout << "privateVal = " << privateVal << endl;
    }

protected:
    int protectedVal;

private:
    int privateVal;
};

// 公有继承
class Derived_first : public Base {
public:
    int derivedVal_1;
    void show() {
        cout << "show()\n";
        // 公有和保护类型可以正常访问
        cout << "publicVal = " << publicVal << endl;
        cout << "protectedVal = " << protectedVal << endl;
        cout << "derivedVal = " << derivedVal_1 << endl;
        // 私有成员变量不能访问
        // cout << "privateVal = " << privateVal << endl;
    }
};

// 保护继承
class Derived_second : protected Base {
public:
    int derivedVal_2;
    void show() {
        cout << "show()\n";
        // 公有成员变为了保护类型的成员
        cout << publicVal << " = publicVal\n"; 
        cout << protectedVal << " = protectedVal\n";
        // 私有成员变量不能访问
        // cout << privateVal << " = privateVal\n";

        cout << derivedVal_2 << " = derivedVal\n";
    }
};

// 私有继承
class Derived_third : private Base {
public:
    int derivedVal_3;
    void show() {
        cout << "show()\n";
        // public and protected 类型的成员变更为私有权限类型成员
        cout << publicVal << " = publicVal\n";
        cout << protectedVal << " = protectedVal\n";
        // 私有成员变量不能访问
        // cout << privateVal << " = privateVal\n";

        cout << derivedVal_3 << " = derivedVal\n";
    }
    
};

int main(void) {
    Base base;
    base.publicVal = 0;

    Derived_third derived3;
    
    Derived_second derived2;
    derived2.show();
    Derived_first derived1;

    derived1.publicVal = 1;

    return 0;
}
