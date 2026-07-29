/************************************************************************
 * 文件名：timer_manager.hh
 * 
 * 描述：
*   -
职责分离：
now_ms()（system_clock）：负责给日志提供人类可读的时间，给定时器判断提供低精度的快速比较。
steady_clock::now()（time_point）：负责给定时器提供高精度的休眠计算（sleep_until）。
防止时间回退导致的死锁：system_clock 可能会因为 NTP 同步发生回退。如果定时器内部用 system_clock 计算休眠时间，一旦时间回退 1 小时，定时器就会死锁 1 小时。而 steady_clock 是单调递增的，完美规避此问题。
 * 接口：
 *   - None
 ************************************************************************/
#pragma once
#include "time_util.hh"
#include <coroutine>
#include <optional>

#include "log/log_single_thread.h"
#include "util/red_black.hh"
using Clock = std::chrono::steady_clock;
using TimePoint = Clock::time_point;

struct TimerTask {
    std::function<void()> callback;
};
struct TimerKey {
    TimePoint expire_time;
    std::uint64_t seq{0};
};

class TimerManager {


    struct TimerKeyLess {
        bool operator()(const TimerKey& a, const TimerKey& b) const {
            if (a.expire_time != b.expire_time) {
                return a.expire_time < b.expire_time;
            }
            return a.seq < b.seq;
        }
    };

    RedBlackTree<TimerKey, TimerTask, TimerKeyLess> timers_;
    std::uint64_t seq_ = 0;

public:


    TimerKey add_timer(TimePoint expire_time,const TimerTask& task) {
        SLOG<<"当前的seq:"<<seq_;
        auto key = TimerKey{
            .expire_time = expire_time,
            .seq = seq_++,
        };
        timers_.insert(
            key,
            task
        );
        return key;
    }

    bool remove_timer(TimerKey key) {
        return timers_.erase(key);
    }

    /// TODO:这里还能优化 std::vector<TimerTask>
    std::vector<TimerTask> process_expired() {
        auto now = Clock::now();
        std::vector<TimerTask> tasks;
        while (true) {
            auto* key = timers_.min_key();
            if (!key) break;
            if (key->expire_time > now) break;
            TimerKey out_key;
            TimerTask task;
            timers_.pop_min(out_key, task);
            tasks.push_back(task);
        }
        return tasks;
    }

    std::optional<std::chrono::milliseconds> next_timeout() const {
        auto* key = timers_.min_key();
        if (!key) return std::nullopt;
        auto now = Clock::now();
        if (key->expire_time <= now) {
            return std::chrono::milliseconds{0};
        }
        return std::chrono::duration_cast<std::chrono::milliseconds>(
            key->expire_time - now
        );
    }
};
