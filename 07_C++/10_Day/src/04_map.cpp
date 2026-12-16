#include <iostream>
#include <map>
#include <string>
#include <unordered_map>

struct Dish {
    int id = 0;
    std::string name;
    double price = 0.0;
};

int main() {
    std::map<int, Dish> dishMap;

    // 插入元素
    dishMap.insert( {1, Dish{1, "Test_name1", 28.5}} );
    // 原地构造插入
    dishMap.emplace(3, Dish{3, "Test_name3", 16.0} );
    // 键不存在则插入, 存在则覆盖
    dishMap[2] = Dish{2, "Test_name2", 22.0};

    dishMap.emplace(4, Dish{4, "Test_name4", 89} );
    // 安全查找
    auto it = dishMap.find(1);
    if (it != dishMap.end()) {
        // it 指向一个 std::pair<const int, Dish>
        // it->first 是键，it->second 是值
        std::cout << "找到菜品: ID=" << it->first
                  << ", 名称=" << it->second.name
                  << ", 价格=" << it->second.price << '\n';
    } else {
        std::cout << "未找到 ID=1\n";
    }

    // 3. 判断存在并修改（count() 返回 0 或 1）
    if (dishMap.count(2)) {
        dishMap[2].price = 24.0;
    }

    // 4. 遍历方式一（C++11 通用）
    std::cout << "--- 遍历方式一 ---\n";
    for (const auto& pair : dishMap) {
        std::cout << "ID:" << pair.first << " -> " << pair.second.name << '\n';
    }

    // 5. 遍历方式二（C++17 结构化绑定，最清爽推荐！）
    std::cout << "--- 遍历方式二 (C++17) ---\n";
    for (const auto& [id, dish] : dishMap) {
        std::cout << "ID:" << id << " -> " << dish.name << " ￥" << dish.price << '\n';
    }

    std::unordered_map<std::string, std::string> User;
    

    // 交互式查询
    int target_id = 0;
    while(true) {
        std::cout << "请输入要查询的菜品 ID (输入 0 退出): ";
        if(!(std::cin >> target_id)) {
            std::cout << "输入格式错误，请输入整数 ID。\n";
            continue;
        }
        if(target_id == 0) break;

        if (auto it = dishMap.find(target_id); it != dishMap.end()) {
            std::cout << "名称: " << it->second.name
                      << ", 价格: ￥" << it->second.price << '\n';
        } else {
            std::cout << "错误：ID=" << target_id
                      << " 不存在（size=" << dishMap.size() << "）\n";
        }
    }

    // 6. 删除与清空
    dishMap.erase(1); // 按 Key 删除，返回删除的个数（0 或 1）
    std::cout << "删除 ID=1 后剩余数量: " << dishMap.size() << '\n';
    dishMap.clear();
    return 0;
}

