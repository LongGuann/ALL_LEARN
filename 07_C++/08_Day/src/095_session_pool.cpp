#include <cstddef>
#include <iostream>
#include <memory>
#include <string>

class Session {
public:
    Session(int fd, const std::string& peer)
        : m_fd(fd), m_peer(peer), m_name(peer) {}

    Session(int fd, const std::string& name, const std::string& peer)
        : m_fd(fd), m_peer(peer), m_name(name) {}

    ~Session() {
        std::cout << "会话 fd=" << m_fd << " 释放\n";
    }

    int fd() const { return m_fd; }
    const std::string& peer() const { return m_peer; }
    const std::string& name() const { return m_name; }

private:
    int m_fd;
    std::string m_peer;
    std::string m_name;
};

class SessionPool {
public:
    static constexpr int kCapacity = 8;

    ~SessionPool() {
        // 按槽位顺序释放，确保退出日志与接入顺序一致（无裸 delete，由 unique_ptr 自动析构）
        for (int i = 0; i < m_count; ++i) {
            m_slots[i].reset();
        }
    }

    bool add(int fd, const std::string& peer) {
        // 1. 遍历查重
        for (int i = 0; i < m_count; ++i) {
            if (m_slots[i] && m_slots[i]->fd() == fd) {
                return false;
            }
        }
        // 2. 容量检查
        if (m_count >= kCapacity) {
            return false;
        }
        // 3. 在第一个空槽位构造 unique_ptr
        m_slots[m_count] = std::make_unique<Session>(fd, peer);
        ++m_count;
        return true;
    }

    bool remove(int fd) {
        for (int i = 0; i < m_count; ++i) {
            if (m_slots[i] && m_slots[i]->fd() == fd) {
                // 必须用 std::move 前移，unique_ptr 禁止拷贝赋值
                for (int j = i; j < m_count - 1; ++j) {
                    m_slots[j] = std::move(m_slots[j + 1]);
                }
                m_slots[m_count - 1].reset();
                --m_count;
                return true;
            }
        }
        return false;
    }

    // 返回裸指针仅供借用访问，不转移所有权
    Session* find(int fd) const {
        for (int i = 0; i < m_count; ++i) {
            if (m_slots[i] && m_slots[i]->fd() == fd) {
                return m_slots[i].get();
            }
        }
        return nullptr;
    }

    std::size_t size() const {
        return static_cast<std::size_t>(m_count);
    }

private:
    std::unique_ptr<Session> m_slots[kCapacity];
    int m_count = 0;
};

int main() {
    SessionPool pool;

    auto tryAdd = [&pool](int fd, const std::string& peer) {
        if (pool.add(fd, peer)) {
            std::cout << "加入 fd=" << fd << " " << peer << "\n";
        } else {
            std::cout << "重复 fd=" << fd << " 被拒绝\n";
        }
    };

    tryAdd(3, "alice");
    tryAdd(4, "bob");
    tryAdd(5, "carl");
    std::cout << "当前会话数：" << pool.size() << "\n";

    tryAdd(3, "dup"); // 重复

    pool.remove(4);
    std::cout << "当前会话数：" << pool.size() << "\n";

    for (int fd : {5, 9}) {
        if (Session* s = pool.find(fd)) {
            std::cout << "find fd=" << fd << " -> " << s->peer() << "\n";
        } else {
            std::cout << "find fd=" << fd << " -> 未找到\n";
        }
    }

    std::cout << "（退出）\n";
    return 0;
}
