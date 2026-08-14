/************************************************************************
 * 文件名：buffer.hh
 * 
 * 描述：
 *   - None 
 * 接口：
 *   - None
 ************************************************************************/
#pragma once
#include <span>
#include <vector>
#include "util/common.hh"
/*
 * TODO：所有 parser 的位置都相对于“当前 message 起点”，而 Buffer 自己维护一个 base offset。
 */

class Buffer {
public:
    static constexpr std::size_t kDefaultCapacity = 4096;

    explicit Buffer(std::size_t initialCapacity = kDefaultCapacity) : data_(initialCapacity) {}

    std::span<std::byte> writableSpan() noexcept {
        return {
            data_.data() + writePos_,
            data_.size() - writePos_
        };
    }
    /// FIXME: 这里有问题 需要重新设计
    void ensureWritable(std::size_t n) {
        if (writableBytes() >= n) {
            return;
        }
        // 前面已经消费掉的空间 + 尾部空间
        // 是否足够容纳 n 字节？

        if (readPos_ + writableBytes() >= n) {
            // compact();
            logicAssert(false,"not impl");
            if (writableBytes() >= n) {
                return;
            }
        }

        // 扩容
        const std::size_t required =
            writePos_ + n;
        std::size_t newCapacity =
            std::max(
                data_.size() * 2,
                required
            );

        // 防止初始容量为 0
        if (newCapacity == 0) {
            newCapacity = n;
        }

        data_.resize(newCapacity);
    }

    void commit(std::size_t n) {
        if (n > writableBytes()) {
            throw std::out_of_range(
                "Buffer::commit exceeds writable bytes"
            );
        }
        writePos_ += n;
    }

    std::span<const std::byte> readableSpan() const noexcept {
        return {
            data_.data() + readPos_,
            writePos_ - readPos_
        };
    }

    void consume(std::size_t n) {
        if (n > readableBytes()) {
            throw std::out_of_range(
                "Buffer::consume exceeds readable bytes"
            );
        }

        readPos_ += n;
        // 全部读完，直接把两个游标归零。
        //
        // 不需要真的清空 vector。

        if (readPos_ == writePos_) {
            readPos_ = 0;
            writePos_ = 0;
        }
    }

    std::size_t readableBytes() const noexcept {
        return writePos_ - readPos_;
    }

    std::size_t writableBytes() const noexcept {
        return data_.size() - writePos_;
    }

    std::size_t capacity() const noexcept {
        return data_.size();
    }

    bool empty() const noexcept {
        return readPos_ == writePos_;
    }
private:

    std::vector<std::byte> data_;
    std::size_t readPos_ = 0;
    std::size_t writePos_ = 0;
};
