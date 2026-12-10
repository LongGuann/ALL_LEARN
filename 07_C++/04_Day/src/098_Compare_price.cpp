#include <iostream>
#include <string>

class Dish {
    private:
        double price;
        std::string name;

    public:
        Dish(double price, std::string name): price(price), name(name) {
            this->price = price;
            this->name = name;
        }
        int comparePrice(Dish other) {
            if(this->price > other.price)
                return 1;
            else if(this->price < other.price)
                return -1;
            else
                return 0;
            
        }
        double getPrice() const{
            return price;
        }
        const std::string& getName() const {
            return name;
        }
        Dish &setName(std::string name) {
            this->name = name;
            return *this;
        }
        Dish &setPrice(double price) {
            this->price = price;
            return *this;
        }

        // 非 const 版本：返回可修改的引用，供非 const 对象优先调用
        std::string& accessName() {
        std::cout << "[非 const 版本] ";
        return name;
        }       

        // const 版本：返回只读的 const 引用，供 const 对象调用
        const std::string& accessName() const {
        std::cout << "[const 版本] ";
        return name;
        }
};


int main(void) {
    Dish dish_1(20.0, "Test_name1");             // 非 const 对象
    const Dish dish_2(30.0, "Test_name2");       // const 对象

    // 1. 测试 const 成员函数：两者都能调
    std::cout << dish_1.getName() << ": " << dish_1.getPrice() << '\n';
    std::cout << dish_2.getName() << ": " << dish_2.getPrice() << '\n';

    // 2. 测试非 const 成员函数：非 const 对象可调，const 对象报错
    dish_1.setPrice(25.0);
    // dish_2.setPrice(35.0); // 取消注释可验证报错：const 对象不能调用非 const 成员函数

    // 3. 测试 const / 非 const 重载分派
    dish_1.accessName() = "New_name1";           // 匹配非 const 版本，且可直接修改 name
    std::cout << dish_1.accessName() << '\n';    // 依然匹配非 const 版本
    std::cout << dish_2.accessName() << '\n';    // 匹配 const 版本
    // dish_2.accessName() = "Fail";             // 取消注释可验证报错：返回值是 const 引用

    return 0;
    return 0;
}
