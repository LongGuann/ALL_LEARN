#include <algorithm>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <iostream>
#include <string>

struct ServerConfig {
    uint16_t    port     = 8080;
    int         maxConn  = 64;
    std::string logPath  = "logs/server.log";
    int         logLevel = 1;
};

class ConfigLoader {
public:
    static bool load(const std::string& path, ServerConfig& out, std::string& errMsg) {
        std::ifstream fin(path);
        if(!fin.is_open()) {
            errMsg = "open file is failed: " + path;
            return  false;
        }

        std::string line;
        int lineNo = 0;
        while (getline(fin, line)) {
            ++lineNo;   // 注释和空行计入行号
            
            // 去掉前后空白, 如果为空或首个字符是'#' , continue
            line = trim(line);
            if (line.empty() || line[0] == '#')  continue;

            // 查找'='(line.fend('=')), 找不到则是这errMag并返回
            size_t pos = line.find('=');
            if(pos == std::string::npos) {
                errMsg = "第" + std::to_string(lineNo) + "行: 格式错误, 应为 key = value";
                return false;
            }

            // key value 两侧的空格去掉
            std::string key = trim(line.substr(0, pos));
            std::string val = trim(line.substr(pos + 1));

            // 匹配四个已知Key赋值
            if(key == "port") out.port = static_cast<uint16_t>(std::stoi(val));
            else if (key == "maxConn") out.maxConn = std::stoi(val);
            else if (key == "logPath") out.logPath = val;
            else if (key == "logLevel") out.logLevel = std::stoi(val);
            else std::cout << "[error] 第 " << lineNo << " 行: 未知配置项" << key << "\n";
        }
        return true;
    }
        
private:
    static std::string trim(const std::string& s) {
        const char* ws = " \t\r";
        auto start = s.find_first_not_of(ws);
        if(start == std::string::npos) return "";
        auto end = s.find_last_not_of(ws);
        return s.substr(start, end -start + 1);
    }
};

int main() {
    ServerConfig cfg;
    std::string err;
    
    std::string path = "conf/server.conf";
    bool ok = ConfigLoader::load(path, cfg, err);

    if (ok) {
        std::cout << "读取 " << path << " 成功\n";
    } else {
        std::cout << "[错误] " << err << "\n";
    }

    // 打印当前 cfg 内容（即使第 7 行报错中断，前 4 项也已经写入 cfg）
    std::cout << "port     = " << cfg.port     << "\n"
              << "maxConn  = " << cfg.maxConn  << "\n"
              << "logPath  = " << cfg.logPath  << "\n"
              << "logLevel = " << cfg.logLevel << "\n";

    // 测试不存在的文件
    ServerConfig cfg2;
    std::string err2;
    if (!ConfigLoader::load("conf/not_exist.conf", cfg2, err2)) {
        std::cout << "\n[不存在文件测试] " << err2 << "\n";
    }

    return 0;
}
