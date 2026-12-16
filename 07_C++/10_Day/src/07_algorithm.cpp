#include <iostream>
#include <vector>
#include <algorithm>

using namespace std;

struct Dish {
    string name_;
    double price;
    bool isSoldOut;
    Dish(std::string name, double price, bool isSoldOut) : name_(name), price(price), isSoldOut(isSoldOut) {}
    string getName() { return name_; }
};

void Dish_Statistics(vector<Dish>& d) {
    double add_price = 0;
    double tmp_price = 20.0;
    int count = 0;
    for(auto &dish : d) {
        add_price += dish.price;
        if(dish.price > tmp_price) 
            ++count;
    }
    cout << "所以菜品的平均价格为: " << add_price / d.size() << endl;
    cout << "价格高于20的菜品数量: " << count << endl;
}

int main() {
    std::vector<Dish> dishes = {
        Dish("宫保鸡丁", 25.0, false),
        Dish("鱼香肉丝", 20.0, true),
        Dish("红烧肉", 30.0, false),
        Dish("清蒸鲈鱼", 35.0, false),
        Dish("水煮鱼", 40.0, true),
    };
    
    Dish_Statistics(dishes);
    return 0;
}

