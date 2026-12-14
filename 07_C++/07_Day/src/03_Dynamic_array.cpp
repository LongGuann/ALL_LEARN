#include <iostream>
#include <ostream>
#include <string>
#include <cstring> // 用于 strcmp 等，如果只用 std::string 则不需要
#include <vector>

// 1. 定义菜品结构体
class Dish {
    public:
    std::string name;
    double price;

    // 构造函数方便初始化
    Dish(const std::string& n = "", double p = 0.0) : name(n), price(p) {}
};

// 2. 简单的动态数组管理器
class DishMenu {
private:
    std::vector<std::string> dishes;
    int capacity;      // 当前数组容量
    int count;         // 当前实际菜品数量

       

public:
    // 构造函数
    DishMenu() : capacity(0), count(0), dishes(1," ") {
    }

    // 析构函数：确保对象销毁时释放内存
    ~DishMenu() {
        dishes.pop_back();
    }
    // 3. 实现添加菜品功能
    void addDish(const std::string& name, double price) {
        // 在末尾添加新菜品
        dishes.push_back(Dish(name, price));
        count++;

        std::cout << "已添加菜品: " << name << " (价格: " << price << ")" << std::endl;
    }

    // 4. 实现删除菜品功能 (根据名称删除第一个匹配项)
    bool removeDish(const std::string& name) {
        int index = -1;
        // 查找菜品
        for (int i = 0; i < count; ++i) {
            if (dishes[i] == name) {
                index = i;
                break;
            }
        }

        if (index == -1) {
            std::cout << "未找到菜品: " << name << std::endl;
            return false;
        }


        // 可选：如果利用率太低，可以缩容以节省内存
        // if (capacity > 2 && count <= capacity / 4) {
        //     resize(capacity / 2);
        // }

        std::cout << "已删除菜品: " << name << std::endl;
        return true;
    }

    // 显示所有菜品
    void displayMenu() const {
        std::cout << "--- 当前菜单 ---" << std::endl;
        if (count == 0) {
            std::cout << "(空)" << std::endl;
            return;
        }
        for (int i = 0; i < count; ++i) {
            std::cout << i + 1 << ". " << dishes[i].name
                      << " - ¥" << dishes[i].price << std::endl;
        }
        int idx = 1;
        for(const auto& dish : *this) {
            std::cout << idx++ << ". " << dish.name << " - $" << dish.price << std::endl;
        }
        std::cout << "----------------" << std::endl;
    }

    int getCount() const { return count; }
};

int main() {
    // 创建动态菜单对象
    DishMenu menu;

    // 测试添加
    menu.addDish("红烧肉", 38.0);
    menu.addDish("宫保鸡丁", 28.0);
    menu.addDish("麻婆豆腐", 18.0);

    menu.displayMenu();

    // 测试删除
    menu.removeDish("宫保鸡丁");

    menu.displayMenu();

    // 再次添加测试扩容
    menu.addDish("水煮鱼", 58.0);
    menu.addDish("烤鸭", 88.0);
    menu.addDish("凉拌黄瓜", 12.0); // 触发扩容

    menu.displayMenu();

    // 程序结束时，menu 的析构函数会自动调用 delete[] dishes
    // 无需手动 delete，避免了内存泄漏
    return 0;
}
