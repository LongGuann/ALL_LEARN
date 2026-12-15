#include <cstddef>
#include <cstring>
#include <iostream>
#include <utility>
#include <vector>

class MyString {
    char* data_ = nullptr;
    std::size_t size_ = 0;

public:
    // 构造函数 --> 接受str 打印日志
    MyString(const char* str = "");
    ~MyString();

    // 拷贝构造
    MyString(const MyString& other);
    // 拷贝赋值
    MyString& operator=(const MyString& other);

    // 移动构造
    MyString(MyString&& other) noexcept;
    // 移动赋值
    MyString& operator=(MyString&& other) noexcept;

    const char* c_str() const { return data_ ? data_ : "(empty)"; }
};
