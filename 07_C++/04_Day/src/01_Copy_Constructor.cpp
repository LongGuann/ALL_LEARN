#include <iostream>
#include <ostream>

class B {
private:
    int *ptr;

public:
    B(int data) {
        ptr = new int(data);
        std::cout << data << std::endl;
    }

    B(const B &other) {
        ptr = new int(*other.ptr);
        std::cout << "cout\n";
        std::cout << *other.ptr << std::endl;
    }

    ~B() { delete ptr; }

};

int main(void) {
    B b1(10);
    B b2 = b1;
    B b3(b2);
    

    return 0;
}
