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
 *
 *  3. 纯虚构析写函数体是为了保证内存安全, C++的安全特性导致他链接报错?
 *
 *  4. 不用虚构析是因为他没有在子类中复用
 *
 *  5. 1中delete clients[i] 执行的是当前数组选择的内容的构析, 如果~Session非虚(不会)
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
