#include "session.h"

#include <arpa/inet.h>
#include <asm-generic/socket.h>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <iostream>
#include <iterator>
#include <netinet/in.h>
#include <poll.h>
#include <string>
#include <sys/socket.h>
#include <unistd.h>

const int kMaxClients = 4;

int createListenSocket(int port) {
    
    int fd = ::socket(AF_INET, SOCK_STREAM, 0);
    if(fd < 0) {
        perror("socket");
        ::close(fd);
        return -1;
    }
    
    int opt = 1;
    if((::setsockopt(fd, SOL_SOCKET, SO_REUSEADDR, &opt, sizeof(opt))) < 0) {
        perror("setsockopt");
        ::close(fd);
        return -1;
    }
    
    sockaddr_in addr{};
    addr.sin_family = AF_INET;
    addr.sin_port = htons(port);
    addr.sin_addr.s_addr = htonl(INADDR_ANY);

    if(::bind(fd, reinterpret_cast<sockaddr*>(&addr), sizeof(addr)) < 0) {
        perror("bind");
        ::close(fd);
        return -1;
    }

    if(::listen(fd, 128) < 0) {
        perror("listen");
        ::close(fd);
        return -1;
    }

    return fd;
}

int main(int argc, char** argv) {
    if (argc < 2) {
        std::cerr << "Usage: " << argv[0] << " <port> [echo|upper|mix]\n";
        return 1;
    }

    int port = std::atoi(argv[1]);
    std::string mode = (argc >= 3) ? argv[2] : "mix"; // 默认交替分配 Echo / Upper
    int listen_fd = createListenSocket(port);
    if (listen_fd < 0) {
        return 1;
    }
    std::cout << "Server listening on port " << port << " (mode=" << mode << ")\n";

    Session* clients[kMaxClients];
    for (int i = 0; i < kMaxClients; ++i) {
        clients[i] = nullptr;
    }

    pollfd fds[kMaxClients + 1];
    int conn_seq = 0;

    while (true) {
        int n = 0;
        fds[n].fd = listen_fd;
        fds[n].events = POLLIN;
        fds[n].revents = 0;
        ++n;

        for (int i = 0; i < kMaxClients; ++i) {
            if (clients[i] == nullptr) continue;
            fds[n].fd = clients[i]->fd();
            fds[n].events = POLLIN;
            fds[n].revents = 0;
            ++n;
        }

        if (::poll(fds, n, -1) <= 0) continue;

        if (fds[0].revents & POLLIN) {
            
            sockaddr_in cli_addr{};
            socklen_t cli_len = sizeof(cli_addr);
            
            int client_fd = ::accept(listen_fd, reinterpret_cast<sockaddr*>(&cli_addr), &cli_len);
            if (client_fd >= 0) {
                char ip[INET_ADDRSTRLEN]{};
                ::inet_ntop(AF_INET, &cli_addr.sin_addr, ip, sizeof(ip));
                std::string peer = std::string(ip) + ":" + std::to_string(ntohs(cli_addr.sin_port));

                int slot = -1;
                for (int i = 0; i < kMaxClients; ++i) {
                    if (clients[i] == nullptr) {
                        slot = i;
                        break;
                    }
                }
                if (slot == -1) {
                    std::cout << "[Server] slots full (" << kMaxClients
                              << "), reject " << peer << "\n";
                    ::close(client_fd);
                } else {
                    bool use_echo = (mode == "echo") || (mode == "mix" && (conn_seq++ % 2 == 0));
                    if (use_echo) {
                        clients[slot] = new EchoSession(client_fd, peer);
                    } else {
                        clients[slot] = new UpperSession(client_fd, peer);
                    }
                    std::cout << "[" << clients[slot]->typeName() << " "
                              << clients[slot]->peer() << "] connected (slot=" << slot << ")\n";
                }
            }
        }

        // 主循环：只通过 Session* 调虚函数，绝不判断具体协议类型
        int k = 1;
        for (int i = 0; i < kMaxClients; ++i) {
            if (clients[i] == nullptr) continue;
            short re = fds[k].revents;
            ++k;

            if (re & (POLLIN | POLLHUP | POLLERR)) {
                clients[i]->onReadable();
                if (!clients[i]->closed()) {
                    std::string out = clients[i]->onWritable();
                    if (!out.empty()) {
                        ::write(clients[i]->fd(), out.data(), out.size());
                    }
                }
            }

            if (clients[i]->closed()) {
                ::close(clients[i]->fd());
                delete clients[i];
                clients[i] = nullptr;
            }
        }
    }

    ::close(listen_fd);
    return 0;
}
