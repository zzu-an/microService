/************************************************************************
 * 文件名：transmit.hh
 * 
 * 描述：
 *   - None 
 * 接口：
 *   - None
 ************************************************************************/
#pragma once
#include <cstddef>
#include <span>

enum class IoStatus {
    Ok,
    WantRead,
    WantWrite,
    Closed,
    Error
};

struct IoResult {
    IoStatus status;
    std::size_t bytes = 0;
};

class Transport {
public:
    Transport(int fd):fd_(fd){}

    virtual IoResult TryRead(
        std::span<std::byte> buf
    ) = 0;

    virtual IoResult TryWrite(
        std::span<const std::byte> buf
    ) = 0;
protected:
    int fd_;
};