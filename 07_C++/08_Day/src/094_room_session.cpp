#include <iostream>
#include <memory>
#include <string>

// ==================== 版本 1：双向 shared_ptr（循环引用导致内存泄漏） ====================
namespace bad {

struct Session;

static int g_dtor_count = 0;

struct Room {
    std::string name;
    std::shared_ptr<Session> m_session;

    explicit Room(std::string n) : name(std::move(n)) {}
    ~Room() {
        ++g_dtor_count;
        std::cout << "  [~bad::Room] " << name << "\n";
    }
};

struct Session {
    std::string user;
    std::shared_ptr<Room> m_room; // 错误：强引用回指 Room，形成环

    explicit Session(std::string u) : user(std::move(u)) {}
    ~Session() {
        ++g_dtor_count;
        std::cout << "  [~bad::Session] " << user << "\n";
    }
};

void run() {
    std::cout << "=== 1. 双向 shared_ptr（错误版本） ===\n";
    g_dtor_count = 0;
    std::weak_ptr<Room> roomObserver;
    long countBeforeEnd = 0;

    {
        auto room = std::make_shared<Room>("Lobby");
        auto sess = std::make_shared<Session>("alice");
        roomObserver = room;

        room->m_session = sess;
        sess->m_room = room;

        countBeforeEnd = room.use_count();
        std::cout << "  块结束前：room.use_count=" << room.use_count()
                  << ", session.use_count=" << sess.use_count() << "\n";
    }

    std::cout << "  块结束后：room.use_count=" << roomObserver.use_count()
              << "（外部指针已销毁但仍不为 0）\n";
    std::cout << "强引用：块结束时 room.use_count=" << countBeforeEnd
              << "，析构次数 " << g_dtor_count << "（泄漏）\n\n";
}

} // namespace bad

// ==================== 版本 2：单向 weak_ptr（打破循环引用） ====================
namespace good {

struct Session;

static int g_dtor_count = 0;

struct Room {
    std::string name;
    std::shared_ptr<Session> m_session;

    explicit Room(std::string n) : name(std::move(n)) {}
    ~Room() {
        ++g_dtor_count;
        std::cout << "  析构 Room(" << name << ")\n";
    }
};

struct Session {
    std::string user;
    std::weak_ptr<Room> m_room; // 正确：弱引用观察 Room，不增加强引用计数

    explicit Session(std::string u) : user(std::move(u)) {}
    ~Session() {
        ++g_dtor_count;
        std::cout << "  析构 Session(" << user << ")\n";
    }

    void showRoom() const {
        if (auto r = m_room.lock()) {
            std::cout << "  [weak_ptr::lock] Session(" << user
                      << ") 所属房间：" << r->name << "\n";
        } else {
            std::cout << "  [weak_ptr::lock] 房间已销毁\n";
        }
    }
};

void run() {
    std::cout << "=== 2. Session 使用 weak_ptr 回指（正确版本） ===\n";
    g_dtor_count = 0;
    std::weak_ptr<Room> roomObserver;
    long countBeforeEnd = 0;

    {
        auto room = std::make_shared<Room>("Lobby");
        auto sess = std::make_shared<Session>("alice");
        roomObserver = room;

        room->m_session = sess;
        sess->m_room = room; // 仅增加弱引用计数，不增加强引用计数

        sess->showRoom();
        countBeforeEnd = room.use_count();
        std::cout << "  块结束前：room.use_count=" << room.use_count()
                  << ", session.use_count=" << sess.use_count() << "\n";
    }

    std::cout << "  块结束后：room.use_count=" << roomObserver.use_count() << "\n";
    std::cout << "weak  ：块结束时 room.use_count=" << countBeforeEnd
              << "，析构次数 " << g_dtor_count << "（析构 Room / 析构 Session）\n\n";
}

} // namespace good

int main() {
    bad::run();
    good::run();

    std::cout << "=== 结论 ===\n"
              << "1. 所有权关系：Room 拥有 Session（Room 持 shared_ptr<Session>）。\n"
              << "2. 泄漏根因：若双方都持 shared_ptr，离开作用域后外部指针释放，二者互持导致强引用计数停在 1，永不归零。\n"
              << "3. 破局原则：从属方回指拥有方必须使用 weak_ptr（不增计数），访问时通过 lock() 安全提升为临时 shared_ptr。\n";
    return 0;
}
