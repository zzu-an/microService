/************************************************************************
 * 文件名：timer.h
 * 描述：
 *
 * 接口：
 *   - None
 ************************************************************************/
#pragma once

#include <chrono>

#include "timer_manager.hh"
#include "coro/future/future.hh"
#include "util/red_black.hh"
/*
 * 定时器怎么实现 怎么实现回调？也就是要封装成协程！
 */
using namespace coro;


enum class TimerStatus {
    Timeout,
    Done,
    Init,
};


template<typename T>
struct TimeoutResult {
    TimerStatus status;
    std::optional<T> value;

    bool timeout() const noexcept {
        return status == TimerStatus::Timeout;
    }
};

template<>
struct TimeoutResult<void> {
    TimerStatus status;
    bool timeout() const noexcept {
        return status == TimerStatus::Timeout;
    }
};

template<typename Awaiter>
struct timeout_awaiter {
    using Clock = std::chrono::steady_clock;
    using TimePoint = Clock::time_point;
    using ResType = decltype(std::declval<Awaiter>().await_resume());

    TimePoint expire_time;
    Awaiter* inner;

    scheduler_t* sched = nullptr;

    TimerKey timer_id{};
    TimerStatus status;

    timeout_awaiter(Awaiter* awaiter,uint64_t delay) : inner(awaiter), status(TimerStatus::Init),
                                                        expire_time(Clock::now() + std::chrono::milliseconds(delay)) {
    }

    bool await_ready() {
        return inner->await_ready();
    }

    bool await_suspend(std::coroutine_handle<> h)noexcept {
        sched = get_running_context()->sched;
        timer_id =  get_running_context()->timer_manager.add_timer(expire_time,TimerTask{[this,h]() {
            this->inner->cancel(); // co_await 协程
            this->status = TimerStatus::Timeout;
            this->sched->spawn(h);
        }}
        );
        inner->await_suspend(h);
        return true;
    }

    auto await_resume() {
        if constexpr (std::is_void_v<ResType>) {
            if (status == TimerStatus::Timeout) {
                return TimeoutResult<void>{TimerStatus::Timeout};
            }
            get_running_context()->timer_manager.remove_timer(timer_id);
            inner->await_resume();
            return TimeoutResult<void>{TimerStatus::Done};
        } else {
            if (status == TimerStatus::Timeout) {
                return TimeoutResult<ResType>{TimerStatus::Timeout, std::nullopt};
            }
            get_running_context()->timer_manager.remove_timer(timer_id);
            return TimeoutResult<ResType>{
                TimerStatus::Done,
                inner->await_resume()
            };
        }
    }
};




// template<typename T>
// struct future_continuation_lazy:public future_continuation {
//     future_t * fut = nullptr;
//     scheduler_t* waiter_sched = nullptr;
//     std::coroutine_handle<> waiter{};
//
//
// };
/// 这个是给future设置超时
// template<typename T>
// struct timer_awaiter : coro::future_continuation{
//     using Clock = std::chrono::steady_clock;
//
//
//     explicit timer_awaiter(future_t<T>& f ,std::chrono::microseconds delay)
//         :expire_time_(Clock::now()+delay),fut(&f){
//         this->resume_fn = &timer_awaiter::on_future_done;
//     }
//
//     static void on_future_done(future_continuation* base) noexcept {
//         auto* self = static_cast<timer_awaiter*>(base);
//
//         if (self->waiter && !self->waiter.done()) {
//             self->waiter_sched->spawn(self->waiter);
//         }
//     }
//
//
//     bool await_ready() const noexcept {
//         return fut->is_ready();
//     }
//
//     void await_suspend(std::coroutine_handle<> handle) {
//         // 当前定时事件
//         get_running_context()->timer_manager.add_timer(expire_time_,TimerTask{.handle = handle});
//
//     }
//
//     void await_resume() const noexcept{}
//
// private:
//     Clock::time_point expire_time_;
//     future_t<T>* fut = nullptr;
// };


