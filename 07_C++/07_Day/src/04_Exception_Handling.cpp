#include <cstddef>
#include <cstring>
#include <iostream>

#include <stdexcept>
#include <string>
#include <unistd.h>
#include <fcntl.h>
#include <sys/mman.h>
/*
 *  操作LCD屏幕, 打开设备文件后进行内存映射
 *  设定打开错误的LCD屏幕设备文件 或 内存映射失败就关闭设备文件
 * */

int main(void) {
    // 打开设备文件
    int fd_ = ::open("/dev/fb0", O_RDWR); 
    try {

        if(fd_ < 0) {
            throw std::runtime_error("open file failed");
        }
    
        std::size_t map_size = 800 * 480 * 3;

        void* fb_ptr = ::mmap(nullptr, map_size, PROT_READ | PROT_WRITE, MAP_SHARED, fd_, 0);
        if(fb_ptr == MAP_FAILED) {
            throw std::runtime_error(
                std::string("mmap failed: ") + std::strerror(errno));
        } std::cout << "mmap sucess, ptr = " << fb_ptr << '\n';

        // 释放
        ::munmap(fb_ptr, map_size);
        fb_ptr = MAP_FAILED;

        ::close(fd_);
        fd_ = -1;
    } catch(const std::exception& e) {
        std::cerr << "catch error: " << e.what() << '\n';

        // 关键：如果是 mmap 失败（此时 open 已成功，fd >= 0），必须关闭设备文件
        if (fd_ >= 0) {
            ::close(fd_);
            fd_ = -1;
            std::cout << "device closed in catch block\n";
        }
        return 1;
    }
    return 0;
}
