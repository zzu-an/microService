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
#include <coroutine>
#include <exception>
#include <optional>
#include <utility>
#include <cassert>
#include "pool/thread/thread_context.hh"

namespace coro{


template<typename T>
class future_t;

template<>
class future_t<void>;

/// 这里是所有awaiter需要继承的continuation
struct future_continuation {
    future_continuation* prev = nullptr;
    future_continuation* next = nullptr;

    void (*resume_fn)(future_continuation*) noexcept = nullptr;

    bool linked = false;

    void resume() noexcept {
        if (resume_fn) {
            resume_fn(this);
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

struct future_continuation_list {
    future_continuation* head = nullptr;

    bool empty() const noexcept {
        return head == nullptr;
    }

    void push_front(future_continuation* node) noexcept {
        assert(node);
        assert(!node->linked);

        node->prev = nullptr;
        node->next = head;

        if (head) {
            head->prev = node;
        }

        head = node;
        node->linked = true;
    }

    void remove(future_continuation* node) noexcept {
        if (!node || !node->linked) {
            return;
        }

        if (node->prev) {
            node->prev->next = node->next;
        } else {
            head = node->next;
        }

        if (node->next) {
            node->next->prev = node->prev;
        }

        node->prev = nullptr;
        node->next = nullptr;
        node->linked = false;
    }

    future_continuation* pop_all() noexcept {
        auto* result = head;
        head = nullptr;

        for (auto* cur = result; cur; cur = cur->next) {
            cur->prev = nullptr;
            cur->linked = false;
        }

        return result;
    }
};

template<typename T>
class future_t {
public:
    struct promise_type;
    using handle_t = std::coroutine_handle<promise_type>;

    struct promise_type {
        scheduler_t* sched = nullptr;
        bool completed = false;
        std::exception_ptr exception = nullptr;
        std::optional<T> value;
        future_continuation_list continuations;

        promise_type() noexcept {
            sched = get_running_context()->sched;
        }

        future_t get_return_object() noexcept {
            return future_t{handle_t::from_promise(*this)};
        }

        std::suspend_always initial_suspend() noexcept {
            return {};
        }

        auto final_suspend() noexcept {
            return final_awaiter{};
        }

        void return_value(T v) noexcept(std::is_nothrow_move_assignable_v<T>) {
            value = std::move(v);
        }

        void unhandled_exception() noexcept {
            exception = std::current_exception();
        }

        auto yield_value(manual_sched_t) noexcept {
            return std::suspend_always{};
        }

        auto yield_value(auto_sched_t) noexcept {
            auto h = handle_t::from_promise(*this);
            sched->spawn(h);
            return std::suspend_always{};
        }

        void add_continuation(future_continuation* cont) noexcept {
            assert(cont);

            if (completed) {
                cont->resume();
                return;
            }

            continuations.push_front(cont);
        }

        void remove_continuation(future_continuation* cont) noexcept {
            continuations.remove(cont);
        }

        struct final_awaiter {
            bool await_ready() noexcept {
                return false;
            }

            void await_suspend(handle_t h) noexcept {
                auto& p = h.promise();
                p.completed = true;

                auto* cur = p.continuations.pop_all();

                while (cur) {
                    auto* next = cur->next;
                    cur->next = nullptr;
                    cur->prev = nullptr;
                    cur->resume();
                    cur = next;
                }
            }

            void await_resume() noexcept {}
        };
    };

    struct join_awaiter : future_continuation {
        future_t* fut = nullptr;
        scheduler_t* waiter_sched = nullptr;
        std::coroutine_handle<> waiter{};

        join_awaiter() noexcept {
            this->resume_fn = &join_awaiter::resume_impl;
        }

        explicit join_awaiter(future_t* f) noexcept : fut(f) {
            this->resume_fn = &join_awaiter::resume_impl;
        }

        join_awaiter(const join_awaiter&) = delete;
        join_awaiter& operator=(const join_awaiter&) = delete;

        join_awaiter(join_awaiter&& other) = delete;
        join_awaiter& operator=(join_awaiter&& other) = delete;

        ~join_awaiter() {
            cancel();
        }

        static void resume_impl(future_continuation* base) noexcept {
            auto* self = static_cast<join_awaiter*>(base);

            if (self->waiter && !self->waiter.done()) {
                self->waiter_sched->spawn(self->waiter);
            }
        }

        bool await_ready() const noexcept {
            return !fut || fut->is_ready();
        }

        bool await_suspend(std::coroutine_handle<> h) noexcept {
            assert(fut);
            assert(fut->handle);

            waiter = h;
            waiter_sched = get_running_context()->sched;

            fut->handle.promise().add_continuation(this);
            return true;
        }

        T await_resume() {
            assert(fut);
            return fut->result();
        }

        void cancel() noexcept {
            if (fut && fut->handle && this->linked) {
                fut->handle.promise().remove_continuation(this);
            }
        }
    };

    future_t() noexcept = default;

    explicit future_t(handle_t h) noexcept : handle(h) {}

    ~future_t() {
        destroy();
    }

    future_t(const future_t&) = delete;
    future_t& operator=(const future_t&) = delete;

    future_t(future_t&& other) noexcept
        : handle(std::exchange(other.handle, {})) {}

    future_t& operator=(future_t&& other) noexcept {
        if (this != &other) {
            destroy();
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

    bool is_ready() const noexcept {
        return !handle || handle.done() || handle.promise().completed;
    }

    void resume() {
        if (handle && !handle.done()) {
            handle.promise().sched->spawn(handle);
        }
    }

    T result() {
        assert(handle);

        auto& p = handle.promise();

        if (p.exception) {
            std::rethrow_exception(p.exception);
        }

        assert(p.value.has_value());
        return std::move(*p.value);
    }

    void destroy() noexcept {
        if (handle) {
            handle.destroy();
            handle = {};
        }
    }

private:
    handle_t handle = {};
};

template<>
class future_t<void> {
public:
    struct promise_type;
    using handle_t = std::coroutine_handle<promise_type>;

    struct promise_type {
        scheduler_t* sched = nullptr;
        bool completed = false;
        std::exception_ptr exception = nullptr;
        future_continuation_list continuations;

        promise_type() noexcept {
            sched = get_running_context()->sched;
        }

        future_t get_return_object() noexcept {
            return future_t{handle_t::from_promise(*this)};
        }

        std::suspend_always initial_suspend() noexcept {
            return {};
        }

        auto final_suspend() noexcept {
            return final_awaiter{};
        }

        void return_void() noexcept {}

        void unhandled_exception() noexcept {
            exception = std::current_exception();
        }

        auto yield_value(manual_sched_t) noexcept {
            return std::suspend_always{};
        }

        auto yield_value(auto_sched_t) noexcept {
            auto h = handle_t::from_promise(*this);
            sched->spawn(h);
            return std::suspend_always{};
        }

        void add_continuation(future_continuation* cont) noexcept {
            assert(cont);

            if (completed) {
                cont->resume();
                return;
            }

            continuations.push_front(cont);
        }

        void remove_continuation(future_continuation* cont) noexcept {
            continuations.remove(cont);
        }

        struct final_awaiter {
            bool await_ready() noexcept {
                return false;
            }

            void await_suspend(handle_t h) noexcept {
                auto& p = h.promise();
                p.completed = true;

                auto* cur = p.continuations.pop_all();

                while (cur) {
                    auto* next = cur->next;
                    cur->next = nullptr;
                    cur->prev = nullptr;
                    cur->resume();
                    cur = next;
                }
            }

            void await_resume() noexcept {}
        };
    };

    struct join_awaiter : future_continuation {
        future_t* fut = nullptr;
        scheduler_t* waiter_sched = nullptr;
        std::coroutine_handle<> waiter{};

        join_awaiter() noexcept {
            this->resume_fn = &join_awaiter::resume_impl;
        }

        explicit join_awaiter(future_t* f) noexcept : fut(f) {
            this->resume_fn = &join_awaiter::resume_impl;
        }

        join_awaiter(const join_awaiter&) = delete;
        join_awaiter& operator=(const join_awaiter&) = delete;

        join_awaiter(join_awaiter&& other) = delete;
        join_awaiter& operator=(join_awaiter&& other) = delete;

        ~join_awaiter() {
            cancel();
        }

        static void resume_impl(future_continuation* base) noexcept {
            auto* self = static_cast<join_awaiter*>(base);

            if (self->waiter && !self->waiter.done()) {
                self->waiter_sched->spawn(self->waiter);
            }
        }

        bool await_ready() const noexcept {
            return !fut || fut->is_ready();
        }

        bool await_suspend(std::coroutine_handle<> h) noexcept {
            assert(fut);
            assert(fut->handle);

            waiter = h;
            waiter_sched = get_running_context()->sched;

            fut->handle.promise().add_continuation(this);
            return true;
        }

        void await_resume() {
            assert(fut);
            fut->result();
        }

        void cancel() noexcept {
            if (fut && fut->handle && this->linked) {
                fut->handle.promise().remove_continuation(this);
            }
        }
    };

    future_t() noexcept = default;

    explicit future_t(handle_t h) noexcept : handle(h) {}

    ~future_t() {
        destroy();
    }

    future_t(const future_t&) = delete;
    future_t& operator=(const future_t&) = delete;

    future_t(future_t&& other) noexcept
        : handle(std::exchange(other.handle, {})) {}

    future_t& operator=(future_t&& other) noexcept {
        if (this != &other) {
            destroy();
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

    bool is_ready() const noexcept {
        return !handle || handle.done() || handle.promise().completed;
    }

    void resume() {
        if (handle && !handle.done()) {
            handle.promise().sched->spawn(handle);
        }
    }

    void result() {
        assert(handle);

        auto& p = handle.promise();

        if (p.exception) {
            std::rethrow_exception(p.exception);
        }
    }

    void destroy() noexcept {
        if (handle) {
            handle.destroy();
            handle = {};
        }
    }

private:
    handle_t handle = {};
};



}
