#pragma once
#include <chrono>
#include "timer_manager.hh"
#include "coro/future/Lazy.hh"
using namespace coro;


struct sleep_awaiter {
    using Clock = std::chrono::steady_clock;
    using TimePoint = Clock::time_point;

    TimePoint expire_time;
    scheduler_t* sched = nullptr;
    TimerKey timer_id{};

    sleep_awaiter(uint64_t delay):expire_time(Clock::now()+ std::chrono::milliseconds(delay)){}

    bool await_ready() {
        return false;
    }

    void await_suspend(std::coroutine_handle<> h) noexcept {
        sched = get_running_context()->sched;
        timer_id =  get_running_context()->timer_manager.add_timer(expire_time,TimerTask{[this,h]() {
            this->sched->spawn(h);
        }}
        );
    }

    auto coAwait(Executor*) {
        return std::move(*this);
    }

    void await_resume() {}
};

inline Lazy<void> Sleep(uint64_t ms){
    co_await sleep_awaiter(ms);
}