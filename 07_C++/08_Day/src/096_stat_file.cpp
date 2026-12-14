#include <cstdio>
#include <fstream>
#include <ios>
#include <iostream>
#include <string>

struct FileStat {
    int         lines         = 0;
    long long   bytes         = 0;
    int         longestLineNo = 0; // 顺手记录最长行是第几行，方便对齐输出
    std::string longestLine;
};

FileStat statFile(const std::string& path) {
    FileStat st;
    std::ifstream fin(path, std::ios::binary);
    if (!fin.is_open()) {
        return st; // 文件不存在，返回空 FileStat，不崩溃
    }

    fin.seekg(0, std::ios::end);
    st.bytes = fin.tellg();
    fin.seekg(0, std::ios::beg);
    std::string line;

    while(getline(fin, line)) {
        ++st.lines;
        if(line.size() > st.longestLine.size()) {
            st.longestLine = line;
            st.longestLineNo = st.lines;
        }
    }
    return st;
}

int main() {
    std::string path = "logs/hyper.log";
    FileStat st = statFile(path);

    std::cout << "文件：" << path << "\n"
              << "行数：" << st.lines << "\n"
              << "字节：" << st.bytes << "\n"
              << "最长行（第 " << st.longestLineNo << " 行，"
              << st.longestLine.size() << " 字节）：" << st.longestLine << "\n";

    // 验收测试：不存在的文件
    FileStat empty = statFile("logs/not_exist.log");
    std::cout << "\n[不存在文件测试] 行数=" << empty.lines
              << " 字节=" << empty.bytes << "\n";
    return 0;
}
