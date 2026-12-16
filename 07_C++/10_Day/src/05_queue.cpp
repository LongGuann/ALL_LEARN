#include <iostream>
#include <iterator>
#include <string>
#include <queue>

using namespace std;

struct Order {
    int orderId_;
    string dishName_;
};


void List_Operate (queue<Order> &orderQueue) {
    int opera = 0;
    while(true) {
        cout << "请选择当前订单操作: (1: 创建新订单 2: 取出最旧订单 3: 查看待处理订单数)\n";
        if(!(std::cin >> opera)) {
            std::cout << "输入格式错误，请输入整数 ID。\n";
            continue;
        }
        if(opera == 0) break;
        if(opera == 1) {
            int tmp_id;
            string tmp_name;
            cout << "请输入订单ID号 订单名: ";
            cin >> tmp_id >> tmp_name;
            orderQueue.push(Order{tmp_id, tmp_name});
            cout << "订单创建成功\n";
        }
        if(opera == 2) {
            cout << "预计取出订单ID 订单名为: " << orderQueue.front().orderId_
                 << " " << orderQueue.front().dishName_ << endl;
            orderQueue.pop();
            cout << "最旧订单取出成功\n";
        }
        if(opera == 3) {
            cout << "当前待处理订单数: " << orderQueue.size() << "\n";
            cout << "当前最新订单为: " << orderQueue.back().orderId_
                 << " " << orderQueue.back().dishName_ << endl;
        }
        
    
   }
}

int main () {

    queue<Order> orderQueue;
    
    List_Operate(orderQueue);

    return 0;
}

