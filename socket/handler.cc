#include "handler.hh"
#include <fcntl.h>
#include <unistd.h>
#include <sys/socket.h>
#include <netinet/tcp.h>
#include <netinet/in.h>

// fcntl 封装
bool Handler::set_nonblock(bool enable) const {
    int flags = fcntl(fd_, F_GETFL, 0);
    if (flags == -1) return false;
    if (enable)
        flags |= O_NONBLOCK;
    else
        flags &= ~O_NONBLOCK;
    return fcntl(fd_, F_SETFL, flags) != -1;
}

bool Handler::get_nonblock() const {
    int flags = fcntl(fd_, F_GETFL, 0);
    return (flags & O_NONBLOCK) != 0;
}

bool Handler::set_cloexec(bool enable) const {
    int flags = fcntl(fd_, F_GETFD, 0);
    if (flags == -1) return false;
    if (enable)
        flags |= FD_CLOEXEC;
    else
        flags &= ~FD_CLOEXEC;
    return fcntl(fd_, F_SETFD, flags) != -1;
}

bool Handler::get_cloexec() const {
    int flags = fcntl(fd_, F_GETFD, 0);
    return (flags & FD_CLOEXEC) != 0;
}

// setsockopt 封装
bool Handler::set_reuseaddr(bool enable) const {
    int opt = enable ? 1 : 0;
    return setsockopt(fd_, SOL_SOCKET, SO_REUSEADDR, &opt, sizeof(opt)) == 0;
}

bool Handler::get_reuseaddr() const {
    int opt = 0; socklen_t len = sizeof(opt);
    return getsockopt(fd_, SOL_SOCKET, SO_REUSEADDR, &opt, &len) == 0 && opt;
}

bool Handler::set_keepalive(bool enable) const {
    int opt = enable ? 1 : 0;
    return setsockopt(fd_, SOL_SOCKET, SO_KEEPALIVE, &opt, sizeof(opt)) == 0;
}

bool Handler::get_keepalive() const {
    int opt = 0; socklen_t len = sizeof(opt);
    return getsockopt(fd_, SOL_SOCKET, SO_KEEPALIVE, &opt, &len) == 0 && opt;
}

bool Handler::set_nodelay(bool enable) const {
    int opt = enable ? 1 : 0;
    return setsockopt(fd_, IPPROTO_TCP, TCP_NODELAY, &opt, sizeof(opt)) == 0;
}

bool Handler::get_nodelay() const {
    int opt = 0; socklen_t len = sizeof(opt);
    return getsockopt(fd_, IPPROTO_TCP, TCP_NODELAY, &opt, &len) == 0 && opt;
}

// close 关闭方式
bool Handler::set_linger(bool enable, int linger_sec) const {
    struct linger ling;
    ling.l_onoff = enable ? 1 : 0;
    ling.l_linger = linger_sec;
    return setsockopt(fd_, SOL_SOCKET, SO_LINGER, &ling, sizeof(ling)) == 0;
}

bool Handler::get_linger(bool& enable, int& linger_sec) const {
    struct linger ling;
    socklen_t len = sizeof(ling);
    if (getsockopt(fd_, SOL_SOCKET, SO_LINGER, &ling, &len) != 0) return false;
    enable = ling.l_onoff != 0;
    linger_sec = ling.l_linger;
    return true;
}

int Handler::fd() const {
    return fd_;
}

void Handler::set_fd(int fd) {
    this->fd_ = fd;
}

Handler::FdType Handler::type() const {
    return type_;
}

void Handler::set_type(FdType type) {
    this->type_ = type;
}

bool Handler::shutdown_read() const {
    return ::shutdown(fd_, SHUT_RD) == 0;
}

bool Handler::shutdown_write() const {
    return ::shutdown(fd_, SHUT_WR) == 0;
}

bool Handler::shutdown_rdwr() const {
    return ::shutdown(fd_, SHUT_RDWR) == 0;
}


/// 监听可读
uint32_t Handler::get_enableRead_event(bool ET) {
    if (ET) return EPOLLIN | EPOLLET;
    return EPOLLIN;
}
/// 监听可写
uint32_t Handler::get_enableWrite_event(bool ET) {
    return EPOLLOUT | EPOLLET;
}
/// 监听读写
uint32_t Handler::get_enableReadWrite_event(bool ET) {
    return EPOLLIN | EPOLLOUT | EPOLLET;
}
/// 清除监听
uint32_t Handler::get_disable_event(bool ET) {
    return EPOLLET;
}