//
// Created by an on 2026/3/26.
//
#include "notifier.hh"

#include <cerrno>
#include <unistd.h>
#include <sys/eventfd.h>


bool Notifier::listen() {
    auto fd = init();
    if (fd == -1) return false;
}

void Notifier::notify(uint64_t count) {
    ::write(fd_,&count,sizeof(count));
}

uint64_t Notifier::wakeup() {
    uint64_t count = 0;
    int ret = ::read(fd_,&count,sizeof(count));
    if (ret == -1) {
        if (errno == EAGAIN) {
            return 0;
        }
        return -1;
    }
    return count;
}

int Notifier::init() {
    fd_ = eventfd(0, EFD_CLOEXEC | EFD_NONBLOCK);
    return fd_;
}

