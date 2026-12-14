#include <iostream>
#include <string>

struct Base {
    ~Base() { std::cout << "~Base\n"; }
};

struct Derived : Base {
    std::string buf;
    Derived() : buf(1024, 'x') {}
    ~Derived() { std::cout << "~Derived\n"; }
};


/*
 *  1. 因为*p是Base类型的 1kb数据应该由Derived释放, 但是并没有释放
 *  ~Derived 为什么没执行：~Base() 不是虚函数，delete p 按 p 的静态类型 Base* 直接静态绑定调用 ~Base()，不走虚表，因此 ~Derived() 根本不会执行。
 *
 *  3. 纯虚构析写函数体: 
 *  C++ 析构链的调用机制：
    普通的纯虚函数（如 onReadable() = 0）被子类重写后，基类版本不会被隐式调用，所以不用写函数体；
    但析构函数不一样：派生类析构 ~EchoSession() 执行完后，
编译器一定会静态插入一条对基类析构 Session::~Session() 的调用。
如果 Session::~Session() 只有 = 0 没有函数体，编译能过，但链接器在 EchoSession::~EchoSession() 里找不到符号就会报错：
 *
 * 为什么非多态类不该加虚析构? ?? 
 *  4. 不用虚构析是因为他没有在子类中复用-->例如服务器里的 Buffer、SocketAddr、PollPoller 等值类型或非多态工具类（不打算被继承，也不会通过基类指针 delete）：
白白多占 8 字节 vptr：一旦加了 virtual，每个对象都会多出一个虚表指针，小对象批量放数组时内存膨胀且降低 CPU Cache 命中率；
失去平凡类型优化 & 传递错误设计意图：会让维护者误以为这个类设计来被继承（现代 C++ 甚至会直接标 final 禁止继承）。
 *
 *
 * 第一题 delete clients[i] 时执行谁的析构？若 ~Session() 非虚会出现什么现象、怎么看出问题？
 * 有 virtual ~Session() 时：delete clients[i] 通过虚表动态绑定，先执行具体子类的 ~EchoSession() / ~UpperSession()（打印 destroyed 日志、释放子类的 std::string in_），再自动执行 ~Session()（释放 peer_）。
如果把 ~Session() 改成非虚：
现象：① 只执行 ~Session()，子类析构里的 [EchoSession ...] destroyed 日志完全消失；② 当 in_ 里有超过 SSO（15 字节）的堆数据时直接内存泄漏；③ delete 按基类大小回收子类内存，属于 UB。
怎么看出来：
编译期：开启 -Wall 时 GCC 会直接报 -Wdelete-non-virtual-dtor 警告；
运行期日志：子类析构日志一条都没打出来；
工具实测：用 -fsanitize=address（ASan）或 valgrind 一跑立刻报 new-delete-type-mismatch / memory leak。
 * */
int main(void) {
    Base* p = new Derived;
    /*
     *=================================================================
==142764==ERROR: AddressSanitizer: new-delete-type-mismatch on 0x73a9587e0040 in thread T0:
  object passed to delete has wrong type:
  size of the allocated type:   32 bytes;
  size of the deallocated type: 1 bytes.
    #0 0x777959d2d89f in operator delete(void*, unsigned long) ../../../../src/libsanitizer/asan/asan_new_delete.cpp:190
    #1 0x55af29e553ec in main (/home/longguan/Desktop/Project mamenage/ALL_LEARN/Learn/07_C++/06_Day/build/hw3+0x23ec) (BuildId: 6ae7da0d1579413e5ee87789e28187919691c070)
    #2 0x77795942a600 in __libc_start_call_main ../sysdeps/nptl/libc_start_call_main.h:59
    #3 0x77795942a717 in __libc_start_main_impl ../csu/libc-start.c:360
    #4 0x55af29e552c4 in _start (/home/longguan/Desktop/Project mamenage/ALL_LEARN/Learn/07_C++/06_Day/build/hw3+0x22c4) (BuildId: 6ae7da0d1579413e5ee87789e28187919691c070)

0x73a9587e0040 is located 0 bytes inside of 32-byte region [0x73a9587e0040,0x73a9587e0060)
allocated by thread T0 here:
    #0 0x777959d2c73f in operator new(unsigned long) ../../../../src/libsanitizer/asan/asan_new_delete.cpp:109
    #1 0x55af29e553a3 in main (/home/longguan/Desktop/Project mamenage/ALL_LEARN/Learn/07_C++/06_Day/build/hw3+0x23a3) (BuildId: 6ae7da0d1579413e5ee87789e28187919691c070)
    #2 0x77795942a600 in __libc_start_call_main ../sysdeps/nptl/libc_start_call_main.h:59
    #3 0x77795942a717 in __libc_start_main_impl ../csu/libc-start.c:360
    #4 0x55af29e552c4 in _start (/home/longguan/Desktop/Project mamenage/ALL_LEARN/Learn/07_C++/06_Day/build/hw3+0x22c4) (BuildId: 6ae7da0d1579413e5ee87789e28187919691c070)

SUMMARY: AddressSanitizer: new-delete-type-mismatch (/home/longguan/Desktop/Project mamenage/ALL_LEARN/Learn/07_C++/06_Day/build/hw3+0x23ec) (BuildId: 6ae7da0d1579413e5ee87789e28187919691c070) in main
==142764==HINT: if you don't care about these errors you may set ASAN_OPTIONS=new_delete_type_mismatch=0
==142764==ABORTING
     * */
    delete p;
    return 0;
}
