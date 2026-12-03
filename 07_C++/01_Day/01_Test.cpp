#include <cstddef>
#include <filesystem>
#include <iostream>
#include <string>
#include <sys/socket.h>
#include <netinet/in.h>
#include <arpa/inet.h>
#include <unistd.h>

using namespace std;

namespace Net_Server {
    string ip = "192.168.171.28";
    int port = 8888;
    int server_fd = -1;
    int client_fd = -1;
    void socket_init() {
        server_fd = socket(AF_INET, SOCK_STREAM, 0);
    }
}

namespace Log {
   string file_path = "";
   string content = "";
}

void increment() {
    int v[] = {0,1,2,3,4,5,6,7,8,9};

    for(auto& x : v) 
        ++x;

    for(auto k : v) {
        cout << v[k] << endl;
    }
}
int main(void) {
   
    increment();
    return 0;
}
