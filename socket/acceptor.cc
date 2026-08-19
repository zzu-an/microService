#include "acceptor.hh"

#include <assert.h>
#include <sys/socket.h>
#include <netinet/in.h>
#include <arpa/inet.h>
#include <unistd.h>
#include <cstring>

Acceptor::Acceptor(const std::string& ip, uint16_t port)
    : Handler(-1, FdType::accept_fd), ip_(ip), port_(port) {
    fd_ = ::socket(AF_INET, SOCK_STREAM | SOCK_NONBLOCK | SOCK_CLOEXEC, 0);
    if (fd_ >= 0) {
        // 不能把有副作用的 setsockopt 放在 assert 中；NDEBUG 会整个删除。
        if (!set_reuseaddr(true)) {
            ::close(fd_);
            fd_ = -1;
            return;
        }
        // Linux 会让 accept 得到的 socket 继承监听 socket 的 TCP 选项。
        (void)set_nodelay(true);
    }
}

Acceptor::~Acceptor() {
    close();
}

bool Acceptor::listen(const int backlog) {
    if (fd_ < 0) return false;
    sockaddr_in addr{};
    addr.sin_family = AF_INET;
    addr.sin_port = htons(port_);
    addr.sin_addr.s_addr = inet_addr(ip_.c_str());
    if (::bind(fd_, (sockaddr*)&addr, sizeof(addr)) < 0) return false;
    if (::listen(fd_, backlog) < 0) return false;
    listening_ = true;
    return true;
}

int Acceptor::accept(std::string* peer_ip, uint16_t* peer_port) const {
    if (!peer_ip && !peer_port) {
        return ::accept4(fd_, nullptr, nullptr, SOCK_NONBLOCK | SOCK_CLOEXEC);
    }

    sockaddr_in cli_addr{};
    socklen_t len = sizeof(cli_addr);
    int conn_fd = ::accept4(
        fd_,
        reinterpret_cast<sockaddr*>(&cli_addr),
        &len,
        SOCK_NONBLOCK | SOCK_CLOEXEC
    );
    if (conn_fd >= 0) {
        if (peer_ip) *peer_ip = inet_ntoa(cli_addr.sin_addr);
        if (peer_port) *peer_port = ntohs(cli_addr.sin_port);
    }
    return conn_fd;
}

void Acceptor::close() {
    if (fd_ >= 0) {
        ::close(fd_);
        fd_ = -1;
        listening_ = false;
    }
}
