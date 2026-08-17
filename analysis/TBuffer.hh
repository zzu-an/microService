/************************************************************************
 * 文件名：TBuffer.hh
 * 
 * 描述：
 *   - None 
 * 接口：
 *   - None
 ************************************************************************/
#pragma once
#include <cstddef>
#include <cstring>
#include <vector>

#include "util/common.hh"


/// 连续内存buffer
class TBuffer {
    struct BufferBase {
        std::byte* ptr{};
        size_t length{0};
    };
public:
    static constexpr std::size_t kDefaultCapacity = 4096;

    TBuffer():storage(kDefaultCapacity*4),base_({storage.data(),storage.size()}) {}

    struct Range {
        size_t offset;
        size_t length;
    };

    std::size_t readableBytes() const noexcept {
        return writePos_ - readPos_;
    }

    std::size_t writableBytes() const noexcept {
        return capacity() - writePos_;
    }

    std::size_t capacity() const noexcept {
        return base_.length;
    }

    bool empty() const noexcept {
        return readPos_ == writePos_;
    }

    void ensureWritable(std::size_t n) {
        if (writableBytes()>n){return;}
        // 当前的空间不够 先试一下移动
        if (readPos_+writableBytes() >=n) {
            compact();
            if (writableBytes() > n ){return;}
        }
        std::string out = "realloc not impl:" + std::to_string(n);
        // 需要扩容
        logicAssert(false,out.data());
    }

    std::byte* data(size_t offset = 0) {
        return base_.ptr + offset;
    }

    void compact() {
        if (readPos_==0) return;
        auto n = readableBytes();
        std::memmove(data(),data(readPos_),n);
        readPos_ = 0;
        writePos_ = n;
    }

    void commit(std::size_t n) {
        if (n > writableBytes()) {
            throw std::out_of_range(
                "Buffer::commit exceeds writable bytes"
            );
        }
        writePos_ += n;
    }

    void consume(std::size_t n) {
        if (n > readableBytes()) {
            throw std::out_of_range(
                "Buffer::consume exceeds readable bytes"
            );
        }

        readPos_ += n;
        if (writePos_ - readPos_ ==0) {
            readPos_ = 0;
            writePos_ = 0;
        }
    }

    Range readableRange() const noexcept {
        return {
            readPos_,
            writePos_ - readPos_
        };
    }

    Range writableSpan() const noexcept {
        return {
            writePos_,
            capacity() - writePos_
        };
    }
    std::vector<std::byte> storage;
    BufferBase base_; // data: |   read   |   write    |
    std::size_t readPos_ = 0;
    std::size_t writePos_ = 0;
};
