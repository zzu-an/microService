/************************************************************************
 * 文件名：RWlock.hh
 * 
 * 描述：
 *   - None 
 * 接口：
 *   - None
 ************************************************************************/
#pragma once

#include <atomic>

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
/*
 * 先基于c++书写一个自选版本的读写锁 无系统调用 写优先(写等待的时候 有新的读者 不能进入)  对于 读写速度很快的情况 不适合这个
 */



