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
    IoStatus status = IoStatus::Error;
    std::size_t bytes = 0;
    std::string ToString() const {
        std::string result;
        switch (status) {
            case IoStatus::Ok:        result = "Ok"; break;
            case IoStatus::WantRead:  result = "WantRead"; break;
            case IoStatus::WantWrite: result = "WantWrite"; break;
            case IoStatus::Closed:    result = "Closed"; break;
            case IoStatus::Error:     result = "Error"; break;
        }
        result += ", bytes=" + std::to_string(bytes);
        return result;
    }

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