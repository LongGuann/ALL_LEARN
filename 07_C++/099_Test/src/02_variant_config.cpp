#include <cstdio>
#include <iostream>
#include <string>
#include <variant>

using namespace std;

// std::variant --> union 
struct ConfigEngry {
    string name;    // 配置名字
    variant<int, double, string> value;          // 存放int, double, string 三者之一
};

// 打印函数
void printf_entry(const ConfigEngry& e) {
    // 检查是不是某种类型: std::holds_alternative<类型>(盒子) --> 返回 true/false
    if(holds_alternative<int>(e.value)) 
        cout << e.name << ": [int]" << get<int>(e.value) << endl;
    else if(holds_alternative<double>(e.value))
        cout << e.name << ": [double]" << get<double>(e.value) << endl;
    else if(holds_alternative<string>(e.value))
        cout << e.name << ": [string]" << get<string>(e.value) << endl;

}

int main(void) {
    ConfigEngry c1 {"port", 8080};
    ConfigEngry c2 {"timeout", 3.5};
    ConfigEngry c3 {"host", "127.0.0.1"};

    printf_entry(c1);
    printf_entry(c2);
    printf_entry(c3);

    c1.value = "8080_backup";
    printf_entry(c1);
    return 0;
}
