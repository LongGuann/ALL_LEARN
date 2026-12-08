#include <cstddef>
#include <fcntl.h>
#include <iostream>

#include <ostream>
#include <unistd.h>
#include <sys/mman.h>



class LcdDevice {
private:
    int lcd_fd = -1;
    std::size_t map_size = 0;
public:
    LcdDevice(const std::string& dev_path = "/dev/fb0",
                       std::size_t width = 800,
                       std::size_t height = 480) {
        lcd_fd = open("/dev/fb0",O_RDWR);
        void *ptr = mmap(nullptr, map_size, PROT_READ | PROT_WRITE, MAP_SHARED, lcd_fd, 0);
        
        std::cout << "LcdDevice" << std::endl;
    }
    ~LcdDevice() {
        if(lcd_fd >= 0) {
            ::close(lcd_fd);
            lcd_fd = -1;
        }
        std::cout << "~LcdDevice" << std::endl;
    }
};

int main(void) {
    LcdDevice ld;    

    return 0;
}
