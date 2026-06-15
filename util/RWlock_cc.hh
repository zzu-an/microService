/************************************************************************
 * 文件名：RWlock.hh
 *
 * 描述：
 *   两种读写锁实现，供参考和按需选用：
 *
 *   SpinRWLock  —— 快速路径
 *     单个 atomic<int32_t> 编码状态，无系统调用。
 *     临界区极短（纳秒级）且竞争不激烈时首选。
 *     state: -1=写锁持有, 0=无锁, >0=当前读者数量
 *
 *   CondRWLock  —— 慢速路径（写者优先）
 *     mutex + condition_variable 实现，竞争时线程真正阻塞。
 *     临界区较长或竞争激烈时首选，避免自旋空耗 CPU。
 *
 * RAII guard：
 *   ReadGuard<Lock>  — 构造加读锁，析构释放
 *   WriteGuard<Lock> — 构造加写锁，析构释放
 ************************************************************************/
#pragma once

#include <atomic>
#include <mutex>
#include <condition_variable>

// ── 平台 CPU 暂停指令，降低自旋时的功耗和总线竞争 ──────────────────────────
namespace detail {
inline void cpu_pause() noexcept {
#if defined(__x86_64__) || defined(__i386__)
    __asm__ volatile("pause" ::: "memory");
#elif defined(__aarch64__) || defined(__arm__)
    __asm__ volatile("yield" ::: "memory");
#else
    std::atomic_thread_fence(std::memory_order_seq_cst);
#endif
}
} // namespace detail

// ══════════════════════════════════════════════════════════════════════
//  SpinRWLock  快速路径：纯自旋，无系统调用
// ══════════════════════════════════════════════════════════════════════
class SpinRWLock {
    static constexpr int32_t WRITE_LOCKED = -1;
    std::atomic<int32_t> state_{0};

public:
    // 加读锁：等待写锁释放后 CAS 递增读者计数
    void read_lock() noexcept {
        while (true) {
            int32_t s = state_.load(std::memory_order_relaxed);
            if (s >= 0 &&
                state_.compare_exchange_weak(s, s + 1,
                    std::memory_order_acquire,
                    std::memory_order_relaxed))
                return;
            detail::cpu_pause();
        }
    }

    void read_unlock() noexcept {
        state_.fetch_sub(1, std::memory_order_release);
    }

    // 加写锁：等待所有读者和写者退出后独占
    void write_lock() noexcept {
        int32_t expected = 0;
        while (!state_.compare_exchange_weak(expected, WRITE_LOCKED,
                    std::memory_order_acquire,
                    std::memory_order_relaxed)) {
            expected = 0;
            detail::cpu_pause();
        }
    }

    void write_unlock() noexcept {
        state_.store(0, std::memory_order_release);
    }

    [[nodiscard]] bool try_read_lock() noexcept {
        int32_t s = state_.load(std::memory_order_relaxed);
        return s >= 0 &&
               state_.compare_exchange_strong(s, s + 1,
                    std::memory_order_acquire,
                    std::memory_order_relaxed);
    }

    [[nodiscard]] bool try_write_lock() noexcept {
        int32_t expected = 0;
        return state_.compare_exchange_strong(expected, WRITE_LOCKED,
                    std::memory_order_acquire,
                    std::memory_order_relaxed);
    }
};

// ══════════════════════════════════════════════════════════════════════
//  CondRWLock  慢速路径：写者优先，竞争时真正阻塞
// ══════════════════════════════════════════════════════════════════════
//
//  写者优先策略：新读者在有等待写者时主动让路，防止写者饥饿。
class CondRWLock {
    std::mutex              mtx_;
    std::condition_variable cv_;
    int  readers_{0};
    bool writing_{false};
    int  pending_writers_{0}; // 等待中的写者数量

public:
    void read_lock() {
        std::unique_lock lk(mtx_);
        // 有等待或持有写锁时让路（写者优先）
        cv_.wait(lk, [this] { return !writing_ && pending_writers_ == 0; });
        ++readers_;
    }

    void read_unlock() {
        std::unique_lock lk(mtx_);
        if (--readers_ == 0)
            cv_.notify_all(); // 唤醒可能等待的写者
    }

    void write_lock() {
        std::unique_lock lk(mtx_);
        ++pending_writers_;
        cv_.wait(lk, [this] { return !writing_ && readers_ == 0; });
        --pending_writers_;
        writing_ = true;
    }

    void write_unlock() {
        std::unique_lock lk(mtx_);
        writing_ = false;
        cv_.notify_all(); // 同时唤醒读者和写者，由条件重新裁决
    }

    [[nodiscard]] bool try_read_lock() {
        std::unique_lock lk(mtx_);
        if (writing_ || pending_writers_ > 0) return false;
        ++readers_;
        return true;
    }

    [[nodiscard]] bool try_write_lock() {
        std::unique_lock lk(mtx_);
        if (writing_ || readers_ > 0) return false;
        writing_ = true;
        return true;
    }
};

// ══════════════════════════════════════════════════════════════════════
//  RAII guards — 适用于以上两种锁
// ══════════════════════════════════════════════════════════════════════
template<typename Lock>
class ReadGuard {
    Lock& lk_;
public:
    explicit ReadGuard(Lock& lk) : lk_(lk) { lk_.read_lock(); }
    ~ReadGuard() { lk_.read_unlock(); }
    ReadGuard(const ReadGuard&)            = delete;
    ReadGuard& operator=(const ReadGuard&) = delete;
};

template<typename Lock>
class WriteGuard {
    Lock& lk_;
public:
    explicit WriteGuard(Lock& lk) : lk_(lk) { lk_.write_lock(); }
    ~WriteGuard() { lk_.write_unlock(); }
    WriteGuard(const WriteGuard&)            = delete;
    WriteGuard& operator=(const WriteGuard&) = delete;
};