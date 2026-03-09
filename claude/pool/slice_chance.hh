/************************************************************************
 * 文件名：slice_chance.h
 * 描述：
 *
 * 接口：
 *   - None
 ************************************************************************/
#pragma once
// ============================================================================
// SliceChannel — 跨线程 Slice 传输通道
// 组合: MemoryPool + SPSCQueue<Slice>
// 提供简洁的 Producer/Consumer API
// ============================================================================

#include "./memory_pool.hh"
#include "./slice_bufer.hh"
#include "./spsc_queue.hh"

namespace mempool {

template <size_t QueueCapacity = 1024>
class SliceChannel {
public:
    SliceChannel() = default;
    ~SliceChannel() = default;

    SliceChannel(const SliceChannel&) = delete;
    SliceChannel& operator=(const SliceChannel&) = delete;

    // ---- Producer 端 ----

    // 发送数据: 从内存池分配，拷贝数据，推入队列
    bool send(const void* data, size_t len) {
        Slice slice = Slice::from_pool(pool_, data, len);
        return queue_.try_push(std::move(slice));
    }

    // 发送数据 (阻塞等待队列空位)
    void send_blocking(const void* data, size_t len) {
        Slice slice = Slice::from_pool(pool_, data, len);
        queue_.push(std::move(slice));
    }

    // 获取空 Slice 用于零拷贝写入，然后调用 send_slice 发送
    Slice acquire_slice(size_t capacity) {
        return Slice::allocate(pool_, capacity);
    }

    // 发送已填充的 Slice
    bool send_slice(Slice&& slice) {
        return queue_.try_push(std::move(slice));
    }

    void send_slice_blocking(Slice&& slice) {
        queue_.push(std::move(slice));
    }

    // ---- Consumer 端 ----

    // 尝试接收, 队列空返回 nullopt
    std::optional<Slice> try_recv() {
        return queue_.try_pop();
    }

    // 查看但不取出
    Slice* peek() {
        return queue_.peek();
    }

    // ---- 状态查询 ----

    size_t queue_size() const { return queue_.size(); }
    bool   queue_empty() const { return queue_.empty(); }
    bool   queue_full() const { return queue_.full(); }

    MemoryPool& pool() { return pool_; }
    const MemoryPool& pool() const { return pool_; }

    MemoryPool::Stats pool_stats() const { return pool_.stats(); }

private:
    MemoryPool pool_;
    SPSCQueue<Slice, QueueCapacity> queue_;
};

} // namespace mempool

