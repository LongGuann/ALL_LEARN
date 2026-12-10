#include <iostream>

#include <sys/unistd.h>
#include <sys/socket.h>
#include <netinet/in.h>
#include <arpa/inet.h>
#include <unistd.h>


class TcpConnection {
    int m_fd = -1;
    TcpAddress m_peer_addr;
    bool m_is_valid;

public:
    TcpConnection(int fd_, const TcpAddress& addr);
}

TcpConnection::TcpConnection(int fd_, const TcpAddress& addr) {
    m_fd = ::socket(AF_INET, SOCK_STREAM, 0);

    struct sockaddr_in sock_addr;
    socklen_t sock_len = sizeof(sock_addr);

    sock_addr.sin_family = AF_INET;
    sock_addr.sin_port = htons(8888);
    sock_addr.sin_addr.s_addr = inet_addr("192.168.171.28");

    int res = connect(sock_fd, (struct sockaddr*)&sock_addr, &sock_len);
}

int main(void) {
    
    

    return 0;
}
 
