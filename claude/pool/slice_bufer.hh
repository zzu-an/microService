/************************************************************************
 * 文件名：slice_bufer.h
 * 描述：
 *
 * 接口：
 *   - None
 ************************************************************************/
#pragma once
// ============================================================================
// SliceBuffer — 切片传输载体
//
// Slice 是跨线程传输的基本单元:
//   - 持有内存池分配的数据块
//   - 记录有效数据的 [offset, offset+length) 范围
//   - Move-only, RAII 自动归还内存到池中
//   - 支持子切片 (sub-slice) 视图
// ============================================================================

#include "./memory_pool.hh"
#include <cstdint>
#include <cstring>
#include <utility>
#include <functional>

namespace mempool {

class Slice {
public:
    Slice() = default;

    // 从内存池分配并写入数据
    static Slice from_pool(MemoryPool& pool, const void* data, size_t len) {
        auto result = pool.allocate(len);
        std::memcpy(result.ptr, data, len);

        Slice s;
        s.data_      = static_cast<uint8_t*>(result.ptr);
        s.capacity_  = result.capacity;
        s.offset_    = 0;
        s.length_    = len;
        s.from_pool_ = result.from_pool;
        s.pool_      = &pool;
        s.owned_     = true;
        return s;
    }

    // 从内存池分配空块 (稍后写入)
    static Slice allocate(MemoryPool& pool, size_t capacity) {
        auto result = pool.allocate(capacity);

        Slice s;
        s.data_      = static_cast<uint8_t*>(result.ptr);
        s.capacity_  = result.capacity;
        s.offset_    = 0;
        s.length_    = 0;
        s.from_pool_ = result.from_pool;
        s.pool_      = &pool;
        s.owned_     = true;
        return s;
    }

    // Move only
    Slice(Slice&& other) noexcept { move_from(other); }
    Slice& operator=(Slice&& other) noexcept {
        if (this != &other) {
            release();
            move_from(other);
        }
        return *this;
    }
    Slice(const Slice&) = delete;
    Slice& operator=(const Slice&) = delete;

    ~Slice() { release(); }

    // ---- 数据访问 ----

    const uint8_t* data() const { return data_ ? data_ + offset_ : nullptr; }
    uint8_t*       writable_data() { return data_ ? data_ + offset_ : nullptr; }
    size_t         length() const { return length_; }
    size_t         capacity() const { return capacity_; }
    bool           empty() const { return length_ == 0; }
    bool           valid() const { return data_ != nullptr; }

    // 设置有效数据长度 (写入完成后调用)
    void set_length(size_t len) {
        assert(offset_ + len <= capacity_);
        length_ = len;
    }

    // 追加数据
    size_t append(const void* src, size_t len) {
        size_t avail = capacity_ - offset_ - length_;
        size_t to_copy = (len < avail) ? len : avail;
        std::memcpy(data_ + offset_ + length_, src, to_copy);
        length_ += to_copy;
        return to_copy;
    }

    // ---- 子切片 (非拥有视图) ----

    // 创建子切片视图, 不拥有内存 (调用者需保证原 Slice 生命周期)
    Slice sub_slice(size_t off, size_t len) const {
        assert(off + len <= length_);
        Slice s;
        s.data_      = data_;
        s.capacity_  = capacity_;
        s.offset_    = offset_ + off;
        s.length_    = len;
        s.from_pool_ = false;
        s.pool_      = nullptr;
        s.owned_     = false; // 非拥有
        return s;
    }

    // ---- 所有权转移 ----

    // 释放所有权，调用者负责归还
    struct RawSlice {
        uint8_t* data;
        size_t   capacity;
        bool     from_pool;
    };

    RawSlice detach() {
        RawSlice raw{data_, capacity_, from_pool_};
        data_ = nullptr;
        capacity_ = 0;
        offset_ = 0;
        length_ = 0;
        owned_ = false;
        return raw;
    }

private:
    void release() {
        if (data_ && owned_ && pool_) {
            pool_->deallocate(data_, capacity_, from_pool_);
        }
        data_ = nullptr;
    }

    void move_from(Slice& other) {
        data_      = other.data_;
        capacity_  = other.capacity_;
        offset_    = other.offset_;
        length_    = other.length_;
        from_pool_ = other.from_pool_;
        pool_      = other.pool_;
        owned_     = other.owned_;
        // 清空 other
        other.data_  = nullptr;
        other.owned_ = false;
    }

    uint8_t*    data_      = nullptr;
    size_t      capacity_  = 0;
    size_t      offset_    = 0;
    size_t      length_    = 0;
    bool        from_pool_ = false;
    bool        owned_     = false;
    MemoryPool* pool_      = nullptr;
};

// ---------------------------------------------------------------------------
// SliceChannel — 组合: 内存池 + SPSC 队列, 封装 Producer/Consumer API
// ---------------------------------------------------------------------------

} // namespace mempool

