/*
 *  为Order重载 + 运算符, 实现两个订单合并
 *  重载 == 运算符 , 判断两个订单是否为同一桌订单
 *
 * */

#include <iostream>
#include <vector>

using namespace std;

class Order {
    private:
        int tableId_;           // 桌号
        vector<string> items_;  // 菜品列表
        double totalAmount_;    // 总金额
    public:
        bool operator==(const Order& other) const {
            return (tableId_ == other.tableId_);
        }
        Order operator+(const Order& other) const;
};

Order Order::operator+(const Order& other) const {
    // 拷贝构造全新订单
    Order merged = *this;
    // 拼接菜品列表, 累加总金额
    merged.items_.insert(merged.items_.end(), other.items_.begin(), other.items_.end());
    merged.totalAmount_ += other.totalAmount_;
    return merged;
}

int main(void) {


    return 0;
}
