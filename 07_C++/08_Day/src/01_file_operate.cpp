#include <algorithm>
#include <cstddef>
#include <cstdio>
#include <iostream>
#include <fstream>
#include <cstring>

using namespace std;

bool file_text_copy (const string& src_path, const string& dst_path) {
    ifstream src(src_path);
    ofstream dst(dst_path);
    if(!src.is_open() || !dst.is_open()) return false;

    string line;
    while(getline(src, line)) {
        dst << line << "\n";
    }
    return true;
}

int main () {
    // 1. 写入源文件
    fstream myfile;
    myfile.open("test/example.txt", ios::out | ios::trunc);
    if (!myfile.is_open()) {
        cout << "open example.txt failed\n";
        return -1;
    }
    const char msg[] = "Writing this to a file.\n";
    myfile.write(msg, sizeof(msg) - 1);
    myfile.close();

    // 2. 复制文件
    fstream src, dst;
    src.open("test/example.txt", ios::in | ios::binary);
    dst.open("test/test_copy.txt", ios::out | ios::binary | ios::trunc);
    if (!src.is_open() || !dst.is_open()) {
        cout << "open failed\n";
        return -1;
    }

    char buf[1024];
    
    while (src.read(buf, sizeof(buf)) || src.gcount() > 0) {
        dst.write(buf, src.gcount()); // 读了多少字节，就写多少字节
    }

    src.close();
    dst.close();
    return 0;
}
