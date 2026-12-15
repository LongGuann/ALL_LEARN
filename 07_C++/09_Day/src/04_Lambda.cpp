#include <cmath>
#include <iostream>
#include <string>
#include <vector>    // 动态数组
#include <algorithm> // 排序


class Student {
    std::string name;
    int age;
    int score;
    double height;

public:
    Student(std::string name, int age, int score, double height) 
        : name(name), age(age), score(score), height(height) {}
    ~Student() {}

    int getScore() const { return score; }
    const std::string& getName() const { return name; }
};

// 成绩数据库中的成绩排序

int main() {
    Student s1("张三", 19, 100, 1.88);
    Student s2("李四", 19, 99, 1.78);
    Student s3("王五", 20, 98, 1.68);
  
    std::vector<Student> students{s1, s2, s3};
    
    std::sort(students.begin(), 
              students.end(), 
              [](const Student& a, const Student& b) {
                    return a.getScore() < b.getScore();
              }
    );

    for(const auto& s : students) {
        std::cout << s.getName() << ":" << s.getScore() << '\n';
    }

    return 0;
}

