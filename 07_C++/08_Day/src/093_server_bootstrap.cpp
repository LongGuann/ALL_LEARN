#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <ctime>
#include <fstream>
#include <iostream>
#include <memory>
#include <string>

// ==================== 1. ConfigLoader（复用作业一） ====================
struct ServerConfig {
    uint16_t    port     = 8080;
    int         maxConn  = 64;
    std::string logPath  = "logs/bootstrap.log";
    int         logLevel = 1;
};

class ConfigLoader {
public:
    static bool load(const std::string& path, ServerConfig& out, std::string& errMsg) {
        std::ifstream fin(path);
        if (!fin.is_open()) {
            errMsg = "无法打开配置文件：" + path;
            return false;
        }

        std::string line;
        int lineNo = 0;
        while (std::getline(fin, line)) {
            ++lineNo;
            line = trim(line);
            if (line.empty() || line[0] == '#') {
                continue;
            }
            std::size_t pos = line.find('=');
            if (pos == std::string::npos) {
                errMsg = "第 " + std::to_string(lineNo) + " 行：格式错误，应为 key = value";
                return false;
            }
            std::string key = trim(line.substr(0, pos));
            std::string val = trim(line.substr(pos + 1));

            if (key == "port") {
                out.port = static_cast<uint16_t>(std::stoi(val));
            } else if (key == "maxConn") {
                out.maxConn = std::stoi(val);
            } else if (key == "logPath") {
                out.logPath = val;
            } else if (key == "logLevel") {
                out.logLevel = std::stoi(val);
            } else {
                std::cout << "[警告] 第 " << lineNo << " 行：未知配置项 " << key << "\n";
            }
        }
        return true;
    }

private:
    static std::string trim(const std::string& s) {
        const char* ws = " \t\r";
        auto start = s.find_first_not_of(ws);
        if (start == std::string::npos) return "";
        auto end = s.find_last_not_of(ws);
        return s.substr(start, end - start + 1);
    }
};

// ==================== 2. FileLogger（复用作业二，带 RAII 析构自动关闭） ====================
class FileLogger {
public:
    ~FileLogger() {
        close();
    }

    bool open(const std::string& path, int minLevel = 1) {
        m_path = path;
        m_minLevel = minLevel;
        m_out.open(path, std::ios::out | std::ios::app);
        return m_out.is_open();
    }

    void log(int level, const std::string& msg) {
        if (level < m_minLevel) {
            return;
        }
        if (!(m_out.is_open() && m_out.good())) {
            std::cout << "[日志] 写入失败\n";
            return;
        }
        m_out << "[" << nowStr() << "][" << levelToStr(level) << "] " << msg << "\n";
        ++m_lines;
    }

    void close() {
        if (m_out.is_open()) {
            m_out.close();
            std::cout << "[退出] 日志已关闭，本次写入 " << m_lines << " 行\n";
        }
    }

private:
    static std::string levelToStr(int level) {
        if (level == 1) return "INFO";
        if (level == 2) return "WARN";
        if (level == 3) return "ERROR";
        return "UNKNOWN";
    }

    static std::string nowStr() {
        std::time_t t = std::time(nullptr);
        char buf[32];
        std::strftime(buf, sizeof(buf), "%Y-%m-%d %H:%M:%S", std::localtime(&t));
        return buf;
    }

    std::ofstream m_out;
    std::string   m_path;
    int           m_minLevel = 1;
    int           m_lines    = 0;
};

// ==================== 3. RecvBuffer（unique_ptr<char[]> 动态扩容，无裸 new/delete） ====================
class RecvBuffer {
public:
    explicit RecvBuffer(std::size_t capacity = 64)
        : m_buf(std::make_unique<char[]>(capacity)), m_cap(capacity), m_len(0) {}

    // 容量不足时倍增扩容，拷入旧数据，旧数组由 unique_ptr<char[]> 自动 delete[]
    void ensure(std::size_t need) {
        if (need <= m_cap) {
            return;
        }
        std::size_t oldCap = m_cap;
        std::size_t newCap = m_cap == 0 ? 64 : m_cap;
        while (newCap < need) {
            newCap *= 2;
        }

        auto newBuf = std::make_unique<char[]>(newCap);
        if (m_len > 0) {
            std::memcpy(newBuf.get(), m_buf.get(), m_len);
        }
        m_buf = std::move(newBuf); // 旧 m_buf 立即触发 default_delete<char[]>（即 delete[]）
        m_cap = newCap;

        std::cout << "[RecvBuffer] 扩容：" << oldCap << " -> " << m_cap << " 字节\n";
    }

    void append(const std::string& data) {
        ensure(m_len + data.size());
        std::memcpy(m_buf.get() + m_len, data.data(), data.size());
        m_len += data.size();
    }

    std::string view() const { return std::string(m_buf.get(), m_len); }
    std::size_t capacity() const { return m_cap; }
    std::size_t size() const { return m_len; }

private:
    std::unique_ptr<char[]> m_buf;
    std::size_t m_cap = 0;
    std::size_t m_len = 0;
};

// ==================== 4. Room & SessionPool（串起作业四与作业五） ====================
struct Room {
    std::string name;
    explicit Room(std::string n) : name(std::move(n)) {}
};

class Session {
public:
    Session(int fd, std::string peer, std::weak_ptr<Room> room)
        : m_fd(fd), m_peer(std::move(peer)), m_room(std::move(room)) {}

    ~Session() {
        std::cout << "[退出] 会话 fd=" << m_fd << " 释放\n";
    }

    void send(const std::string& msg) {
        m_recvBuf.append(msg);
    }

    int fd() const { return m_fd; }
    const std::string& peer() const { return m_peer; }
    std::string roomName() const {
        if (auto r = m_room.lock()) {
            return r->name;
        }
        return "<closed>";
    }

private:
    int m_fd;
    std::string m_peer;
    std::weak_ptr<Room> m_room; // 弱引用回指 Room，避免循环引用
    RecvBuffer m_recvBuf{16};
};

class SessionPool {
public:
    static constexpr int kCapacity = 8;

    ~SessionPool() {
        for (int i = 0; i < m_count; ++i) {
            m_slots[i].reset();
        }
    }

    bool add(int fd, const std::string& peer, const std::shared_ptr<Room>& room) {
        for (int i = 0; i < m_count; ++i) {
            if (m_slots[i] && m_slots[i]->fd() == fd) {
                return false;
            }
        }
        if (m_count >= kCapacity) {
            return false;
        }
        m_slots[m_count] = std::make_unique<Session>(fd, peer, room);
        ++m_count;
        return true;
    }

    int broadcast(const std::string& msg) {
        for (int i = 0; i < m_count; ++i) {
            if (m_slots[i]) {
                m_slots[i]->send(msg);
            }
        }
        return m_count;
    }

    std::size_t size() const { return static_cast<std::size_t>(m_count); }

private:
    std::unique_ptr<Session> m_slots[kCapacity];
    int m_count = 0;
};

int main(int argc, char* argv[]) {
    // 默认读 conf/server_prod.conf；支持传参测试缺失文件场景（如 ./build/Hw6 conf/missing.conf）
    std::string confPath = (argc > 1) ? argv[1] : "conf/server_prod.conf";

    ServerConfig cfg;
    std::string err;
    std::cout << "[启动] 读取配置 " << confPath << "\n";
    if (!ConfigLoader::load(confPath, cfg, err)) {
        std::cout << "[启动失败] " << err << "\n";
        return 1;
    }

    // 注意栈对象析构顺序与声明顺序相反：
    // 先声明 logger，再声明 pool -> 退出时先释放 pool 中全部会话，再关闭 logger
    FileLogger logger;
    if (!logger.open(cfg.logPath, cfg.logLevel)) {
        std::cout << "[启动失败] 无法打开日志文件：" << cfg.logPath << "\n";
        return 1;
    }
    std::cout << "[启动] 日志文件 " << cfg.logPath << " 已打开\n";
    logger.log(1, "服务器启动");

    std::cout << "[监听] 0.0.0.0:" << cfg.port << "，最大连接 " << cfg.maxConn << "\n";
    logger.log(1, "配置加载完成：port=" + std::to_string(cfg.port) +
                  " maxConn=" + std::to_string(cfg.maxConn));

    auto lobby = std::make_shared<Room>("Lobby");
    SessionPool pool;

    if (pool.add(3, "alice", lobby)) {
        std::cout << "[会话] fd=3 alice 接入（房间：" << lobby->name << "）\n";
        logger.log(1, "fd=3 alice 接入");
    }
    if (pool.add(4, "bob", lobby)) {
        std::cout << "[会话] fd=4 bob 接入（房间：" << lobby->name << "）\n";
        logger.log(1, "fd=4 bob 接入");
    }

    int sent = pool.broadcast("hello");
    std::cout << "[广播] hello 发给 " << sent << " 个会话\n";
    logger.log(1, "广播 hello 给 " + std::to_string(sent) + " 个会话");

    // RecvBuffer 扩容演示（unique_ptr<char[]>）
    std::cout << "\n--- RecvBuffer 扩容演示 ---\n";
    RecvBuffer rb(16);
    std::cout << "[RecvBuffer] 初始容量：" << rb.capacity() << " 字节\n";
    rb.append("hello ");
    rb.append("smart pointers with unique_ptr<char[]>!");
    rb.ensure(100);
    std::cout << "[RecvBuffer] 当前数据(" << rb.size() << "B)：" << rb.view() << "\n\n";

    logger.log(1, "服务器退出");
    return 0;
}
