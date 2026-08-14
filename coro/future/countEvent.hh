/************************************************************************
 * 文件名：countEvent.hh
 * 
 * 描述：
 *   - None 
 * 接口：
 *   - None
 ************************************************************************/
#pragma once

#include <atomic>
#include <coroutine>
#include <utility>


class CountEvent {
public:
    CountEvent(size_t count) : _count(count) {}
    CountEvent(const CountEvent&) = delete;
    CountEvent(CountEvent&& other)
        : _count(other._count.exchange(0, std::memory_order_relaxed)),
          _awaitingCoro(std::exchange(other._awaitingCoro, nullptr)) {}

    [[nodiscard]] std::coroutine_handle<> down(size_t n = 1) {
        std::size_t oldCount;
        return down(oldCount, n);
    }
    [[nodiscard]] std::coroutine_handle<> down(size_t& oldCount, std::size_t n) {
        // read acquire and write release, _awaitingCoro store can not be
        // reordered after this barrier
        oldCount = _count.fetch_sub(n, std::memory_order_acq_rel);
        if (oldCount == 1) {
            auto awaitingCoro = _awaitingCoro;
            _awaitingCoro = nullptr;
            return awaitingCoro;
        } else {
            return nullptr;
            // return nullptr instead of noop_coroutine could save one time
            // for accessing the memory.
            // return std::noop_coroutine();
        }
    }
    [[nodiscard]] size_t downCount(size_t n = 1) {
        // read acquire and write release
        return _count.fetch_sub(n, std::memory_order_acq_rel);
    }

    void setAwaitingCoro(std::coroutine_handle<> h) { _awaitingCoro = h; }

private:
    std::atomic<size_t> _count;
    std::coroutine_handle<> _awaitingCoro;
};
