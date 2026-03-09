/************************************************************************
 * 文件名：spsc_queue.h
 * 描述：
 *
 * 接口：
 *   - None
 ************************************************************************/
#pragma once
// ============================================================================
// SPSC Queue — 无锁单生产者单消费者环形队列
// 基于 Lamport 环形缓冲区, cache-line padding 避免伪共享
// ============================================================================

#include <atomic>
#include <cstddef>
#include <type_traits>
#include <new>
#include <cassert>
#include <optional>

namespace mempool {

inline constexpr size_t kDefaultQueueCapacity = 1024;

template <typename T, size_t Capacity = kDefaultQueueCapacity>
class SPSCQueue {
    static_assert((Capacity & (Capacity - 1)) == 0, "Capacity must be power of 2");
    static_assert(std::is_nothrow_move_constructible_v<T>,
                  "T must be nothrow move constructible");

public:
    SPSCQueue() = default;
    ~SPSCQueue() {
        // 清理队列中残留的元素
        while (auto item = try_pop()) {
            // 析构
        }
    }

    SPSCQueue(const SPSCQueue&) = delete;
    SPSCQueue& operator=(const SPSCQueue&) = delete;

    // ---- Producer 端 (单线程调用) ----

    // 尝试入队, 成功返回 true
    bool try_push(T&& item) noexcept {
        const size_t head = head_.load(std::memory_order_relaxed);
        const size_t next_head = (head + 1) & kMask;

        // 检查是否满
        if (next_head == tail_.load(std::memory_order_acquire)) {
            return false; // 队列满
        }

        new (&storage_[head]) T(std::move(item));
        head_.store(next_head, std::memory_order_release);
        return true;
    }

    // 入队，如果满则自旋等待 (适合低延迟场景)
    void push(T&& item) noexcept {
        while (!try_push(std::move(item))) {
            // 可以加 pause / yield 降低功耗
#if defined(_MSC_VER)
            _mm_pause();
#elif defined(__x86_64__) || defined(__i386__)
            __builtin_ia32_pause();
#endif
        }
    }

    // ---- Consumer 端 (单线程调用) ----

    // 尝试出队
    std::optional<T> try_pop() noexcept {
        const size_t tail = tail_.load(std::memory_order_relaxed);

        // 检查是否空
        if (tail == head_.load(std::memory_order_acquire)) {
            return std::nullopt; // 队列空
        }

        T* ptr = reinterpret_cast<T*>(&storage_[tail]);
        T item = std::move(*ptr);
        ptr->~T();

        tail_.store((tail + 1) & kMask, std::memory_order_release);
        return item;
    }

    // 查看队头元素但不出队
    T* peek() noexcept {
        const size_t tail = tail_.load(std::memory_order_relaxed);
        if (tail == head_.load(std::memory_order_acquire)) {
            return nullptr;
        }
        return reinterpret_cast<T*>(&storage_[tail]);
    }

    // ---- 通用查询 ----

    size_t size() const noexcept {
        const size_t head = head_.load(std::memory_order_acquire);
        const size_t tail = tail_.load(std::memory_order_acquire);
        return (head - tail) & kMask;
    }

    bool empty() const noexcept { return size() == 0; }
    bool full() const noexcept { return size() == Capacity - 1; }
    static constexpr size_t capacity() noexcept { return Capacity - 1; }

private:
    static constexpr size_t kMask = Capacity - 1;

    // 存储槽，使用 aligned_storage 避免不必要的默认构造
    using Storage = std::aligned_storage_t<sizeof(T), alignof(T)>;

    // Cache-line 对齐, 避免 head 和 tail 的伪共享
    alignas(64) std::atomic<size_t> head_{0};
    alignas(64) std::atomic<size_t> tail_{0};
    Storage storage_[Capacity];
};

} // namespace mempool

