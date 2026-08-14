/************************************************************************
 * 文件名：tcp_transport.hh
 * 
 * 描述：
 *   - None 
 * 接口：
 *   - None
 ************************************************************************/
#pragma once
#include <cerrno>
#include <sys/socket.h>

#include "transport.hh"
#include "util/common.hh"

struct TcpTransport : public Transport {
    TcpTransport(const int fd):Transport(fd){}

    IoResult TryRead(std::span<std::byte> buf) override {
        ssize_t n = ::recv(fd_,buf.data(),buf.size(),0);
        if (n>0) {
            return { IoStatus::Ok,static_cast<size_t>(n) };
        }else if (n==0) {
            return { IoStatus::Closed,0 };
        }else {
            if (errno == EAGAIN || errno == EWOULDBLOCK) {
                return { IoStatus::WantRead, 0 };
            }
            return  { IoStatus::Error , 0 };
        }
    };

    IoResult TryWrite(std::span<const std::byte> buf) override {
        logicAssert(false,"not impl!");
    };
};
