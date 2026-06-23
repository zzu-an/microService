/************************************************************************
 * 文件名：coco.h
 * 描述：这个是单线程协程调度器的实现文件
 *
 * 接口：
 *   - None
 ************************************************************************/
#pragma once
#include <optional>

#include "../executor/schedule.hh"


namespace coro {

template<typename T>
struct future_t {
    struct promise_type {
        // NOTE: 协程状态保存在promise_type里 所以协程调度器也保存在这里比较合适
        scheduler_t* sched = nullptr;

        std::queue<std::coroutine_handle<>> join_awaiters;
        bool completed = false;
        std::exception_ptr exception = nullptr;
        std::optional<T> value;

        promise_type() {
            sched = &current_scheduler();   // 只在创建协程时读取 TLS
        }

        auto get_return_object() {
            return future_t{
                std::coroutine_handle<promise_type>::from_promise(*this)
            };
        }

        std::suspend_always initial_suspend() noexcept {
            return {};
        }

        struct final_awaiter {
            bool await_ready() noexcept {
                return false;
            }

            void await_suspend(std::coroutine_handle<promise_type> h) noexcept {
                auto& p = h.promise();
                p.completed = true;

                while (!p.join_awaiters.empty()) {
                    auto waiter = p.join_awaiters.front();
                    p.join_awaiters.pop();

                    if (waiter && !waiter.done()) {
                        p.sched->spawn(waiter);
                    }
                }
            }

            void await_resume() noexcept {}
        };

        auto final_suspend() noexcept {
            return final_awaiter{};
        }

        void return_value(T v) {
            value = std::move(v);
        }

        void unhandled_exception() {
            exception = std::current_exception();
        }

        auto yield_value(manual_sched_t) noexcept {
            return std::suspend_always{};
        }

        auto yield_value(auto_sched_t) noexcept {
            auto h = std::coroutine_handle<promise_type>::from_promise(*this);
            sched->spawn(h);
            return std::suspend_always{};
        }
    };

    struct join_awaiter {
        future_t* coro;

        bool await_ready() const noexcept {
            return !coro->handle ||
                   coro->handle.done() ||
                   coro->handle.promise().completed;
        }

        void await_suspend(std::coroutine_handle<> waiter) noexcept {
            auto& p = coro->handle.promise();

            if (!p.completed) {
                p.join_awaiters.push(waiter);
            } else {
                p.sched->spawn(waiter);
            }
        }

        T await_resume() {
            auto& p = coro->handle.promise();

            if (p.exception) {
                std::rethrow_exception(p.exception);
            }

            return std::move(p.value.value());
        }
    };

    future_t() = default;

    explicit future_t(std::coroutine_handle<promise_type> h)
        : handle(h) {}

    ~future_t() {
        if (handle) {
            handle.destroy();
        }
    }

    future_t(const future_t&) = delete;
    future_t& operator=(const future_t&) = delete;

    future_t(future_t&& other) noexcept
        : handle(std::exchange(other.handle, {})) {}

    future_t& operator=(future_t&& other) noexcept {
        if (this != &other) {
            if (handle) {
                handle.destroy();
            }

            handle = std::exchange(other.handle, {});
        }

        return *this;
    }

    auto operator co_await() noexcept {
        return join();
    }

    join_awaiter join() noexcept {
        return join_awaiter{this};
    }

    void resume() {
        if (handle && !handle.done()) {
            handle.promise().sched->spawn(handle);
        }
    }

    std::coroutine_handle<promise_type> handle = nullptr;
};

template<>
struct future_t<void> {
    struct promise_type {
        scheduler_t* sched = nullptr;

        std::queue<std::coroutine_handle<>> join_awaiters;
        bool completed = false;
        std::exception_ptr exception = nullptr;

        promise_type() {
            sched = &current_scheduler();
        }

        auto get_return_object() {
            return future_t{
                std::coroutine_handle<promise_type>::from_promise(*this)
            };
        }

        std::suspend_always initial_suspend() noexcept {
            return {};
        }

        struct final_awaiter {
            bool await_ready() noexcept {
                return false;
            }

            void await_suspend(std::coroutine_handle<promise_type> h) noexcept {
                auto& p = h.promise();
                p.completed = true;

                while (!p.join_awaiters.empty()) {
                    auto waiter = p.join_awaiters.front();
                    p.join_awaiters.pop();

                    if (waiter && !waiter.done()) {
                        p.sched->spawn(waiter);
                    }
                }
            }

            void await_resume() noexcept {}
        };

        auto final_suspend() noexcept {
            return final_awaiter{};
        }

        void return_void() {}

        void unhandled_exception() {
            exception = std::current_exception();
        }

        auto yield_value(manual_sched_t) noexcept {
            return std::suspend_always{};
        }

        auto yield_value(auto_sched_t) noexcept {
            auto h = std::coroutine_handle<promise_type>::from_promise(*this);
            sched->spawn(h);
            return std::suspend_always{};
        }
    };

    struct join_awaiter {
        future_t* coro;

        explicit join_awaiter(future_t* c)
            : coro(c) {}

        bool await_ready() const noexcept {
            return !coro->handle ||
                   coro->handle.done() ||
                   coro->handle.promise().completed;
        }

        void await_suspend(std::coroutine_handle<> waiter) noexcept {
            auto& p = coro->handle.promise();

            if (!p.completed) {
                p.join_awaiters.push(waiter);
            } else {
                p.sched->spawn(waiter);
            }
        }

        void await_resume() {
            if (coro->handle && coro->handle.promise().exception) {
                std::rethrow_exception(coro->handle.promise().exception);
            }
        }
    };

    future_t() = default;

    explicit future_t(std::coroutine_handle<promise_type> h)
        : handle(h) {}

    ~future_t() {
        if (handle) {
            handle.destroy();
        }
    }

    future_t(const future_t&) = delete;
    future_t& operator=(const future_t&) = delete;

    future_t(future_t&& other) noexcept
        : handle(std::exchange(other.handle, {})) {}

    future_t& operator=(future_t&& other) noexcept {
        if (this != &other) {
            if (handle) {
                handle.destroy();
            }

            handle = std::exchange(other.handle, {});
        }

        return *this;
    }

    void resume() {
        if (handle && !handle.done()) {
            handle.promise().sched->spawn(handle);
        }
    }

    join_awaiter join() noexcept {
        return join_awaiter{this};
    }

    auto operator co_await() noexcept {
        return join();
    }

    std::coroutine_handle<promise_type> handle = nullptr;
};



//
// /**************************** 异步封装 ************************************/
// template<typename F>
// requires std::is_same_v<std::invoke_result_t<F>, future_t>
// future_t async(F&& fn) {
// 	auto coro = fn();
// 	coro.resume();
// 	return coro;
// }
//
// template<typename F>
// requires std::is_same_v<std::invoke_result_t<F>, void>
// future_t async(F&& fn) {
// 	fn();
// 	return future_t{};
// }
//
// template<typename F>
// future_t& async(F& coro) {
// 	coro.resume();
// 	return coro;
// }
//
// template<typename F>
// future_t async(F&& coro) {
// 	coro.resume();
// 	return coro;
// }

}
