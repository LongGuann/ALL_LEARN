#include <cstddef>
#include <cassert>
#include <cstring>
#include <iostream>
#include <ostream>

class Message {
    public:
        Message(const char *d, ::size_t n) {
            data_ = new char[n];
            len_ = n;
            std::memcpy(data_, d, n);
        }
        Message(const Message& other) {
            len_ = other.len_;
            std::memcpy(data_, other.data_, len_);
        }
        Message& operator = (const Message& o) = delete;
        ~Message() {
            delete[] data_; 
        }

        const char* data() const { return data_; }
        ::size_t size() const { return len_; }

    private:
        ::size_t len_ = 0;
        char *data_ = nullptr;

};

int main(void) {
    Message a("hello", 5);
    std::cout << a.data() << " " << std::endl;

    return 0;
}
