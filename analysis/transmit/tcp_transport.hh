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
        while (true) {
            ssize_t n = ::recv(fd_, buf.data(), buf.size(), 0);
            if (n > 0) {
                return {IoStatus::Ok, static_cast<size_t>(n)};
            }
            if (n == 0) {
                return {IoStatus::Closed, 0};
            }
            // Note: 本来不需要循环的 但是担心途中遇到 信号中断
            if (errno == EINTR) {
                continue;
            }

            if (errno == EAGAIN || errno == EWOULDBLOCK) {
                return {IoStatus::WantRead, 0};
            }
            return {IoStatus::Error, 0};
        }
    };

    IoResult TryWrite(std::span<const std::byte> buf) override {
        while (true) {
            ssize_t n = ::send(
                fd_,
                buf.data(),
                buf.size(),
                MSG_NOSIGNAL
            );
            if (n > 0) {
                return {IoStatus::Ok, static_cast<size_t>(n)};
            }
            if (n == 0) {
                return {IoStatus::Closed, 0};
            }
            if (errno == EINTR) {
                continue;
            }
            if (errno == EAGAIN || errno == EWOULDBLOCK) {
                return {IoStatus::WantWrite, 0};
            }
            return {IoStatus::Error, 0};
        }
    };
};
