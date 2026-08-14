
/************************************************************************
 * 文件名：ViaCoroutine.hh
 * 
 * 描述：
 *   - None 
 * 接口：
 *   - None
 ************************************************************************/
#pragma once
#include <cassert>
#include <coroutine>

#include "trait.hh"
#include "Executor.hh"


class ViaCoroutine {
public:
    struct promise_type {
        struct FinalAwaiter {
            FinalAwaiter(Executor::Context ctx):_ctx(ctx) {};
            bool await_ready() const noexcept {
                return false;
            }

            template<typename PromiseType>
            auto await_suspend(std::coroutine_handle<PromiseType> h) noexcept {
                auto & pr = h.promise();
                if (pr._ex) {
                    pr._ex->checkin(pr._continuation, _ctx);
                } else {
                    pr._continuation.resume();
                }
            }
            void await_resume() const noexcept {}
            Executor::Context _ctx;
        };

        promise_type(Executor* ex):_ex(ex),_ctx(Executor::NULLCTX){};
        ViaCoroutine get_return_object() noexcept;

        static void return_void() noexcept {}
        static void unhandled_exception() noexcept { assert(false); }
        static std::suspend_always initial_suspend() noexcept { return {}; }
        FinalAwaiter final_suspend() const noexcept { return {_ctx}; }


        std::coroutine_handle<> _continuation;
        Executor* _ex;
        Executor::Context _ctx;
    };

    ViaCoroutine(const std::coroutine_handle<promise_type> coro) : _coro(coro) {}
    ~ViaCoroutine() {
        if (_coro) {
            _coro.destroy();
            _coro = nullptr;
        }
    }
    ViaCoroutine(const ViaCoroutine&) = delete;
    ViaCoroutine& operator=(const ViaCoroutine&) = delete;
    ViaCoroutine(ViaCoroutine&& other)
        : _coro(std::exchange(other._coro, nullptr)) {}

public:
    /// 生成一个协程帧 由于suspend_always 所以需要resume才会执行，期间不会销毁
    static ViaCoroutine create([[maybe_unused]] Executor* ex) { co_return; }

    void checkin() {
        auto& pr = _coro.promise();
        if (pr._ex) {
            std::function<void()> func = []() {};
            pr._ex->checkin(func, pr._ctx);
        }
    }

    /// 设置 延续点, 并返回 当前协程句柄
    std::coroutine_handle<> getWrappedContinuation(
        std::coroutine_handle<> continuation) {
        // do not call this method on a moved ViaCoroutine,
        assert(_coro);
        auto& pr = _coro.promise();
        if (pr._ex) {
            pr._ctx = pr._ex->checkout();
        }
        pr._continuation = continuation;
        return _coro;
    }
private:
    std::coroutine_handle<promise_type> _coro;
};

inline ViaCoroutine ViaCoroutine::promise_type::get_return_object() noexcept {
    return ViaCoroutine(
            std::coroutine_handle<ViaCoroutine::promise_type>::from_promise(*this)
        );
}




template <typename Awaiter>
struct [[nodiscard]] ViaAsyncAwaiter {
    template <typename Awaitable>
    ViaAsyncAwaiter(Executor * ex, Awaitable && awaitable)
        : _ex(ex),
          _awaiter(getAwaiter(std::forward<Awaitable>(awaitable))),
          _viaCoroutine(ViaCoroutine::create(ex)) {}

    using HandleType = std::coroutine_handle<>;
    using AwaitSuspendResultType = decltype(
        std::declval<Awaiter&>().await_suspend(std::declval<HandleType>())
    );
    bool await_ready() { return _awaiter.await_ready(); }

    AwaitSuspendResultType await_suspend(HandleType continuation) {
        if constexpr (std::is_same_v<AwaitSuspendResultType, bool>) {
            bool should_suspend = _awaiter.await_suspend(
                _viaCoroutine.getWrappedContinuation(continuation));
            // NOTE: ?????
            // should_suspend == false 说明协程没有挂起 此时直接checkin自己的线程就行了
            if (should_suspend == false) {
                _viaCoroutine.checkin();
            }
            return should_suspend;
        } else {
            return _awaiter.await_suspend(
                _viaCoroutine.getWrappedContinuation(continuation));
        }
    }

    auto await_resume() { return _awaiter.await_resume(); }

    Executor* _ex;
    Awaiter _awaiter;
    ViaCoroutine _viaCoroutine;
};  // ViaAsyncAwaiter


/// 可等待对象：
/// - 框架内部对象 : 存在coAwait
/// - 框架外部Awaiter :  用ViaAsyncAwaiter包装一层
/// 不可等待对象：
/// - ReadyAwaiter
template<typename Awaitable>
inline decltype(auto) coAwait(Executor* ex,Awaitable&& awaitable) {
    if constexpr (HasCoAwaitMethod<Awaitable>)
        // 有 coAwait 方法（如 Lazy<T>）
        return getAwaiter(std::forward<Awaitable>(awaitable).coAwait(ex));
    else {
        // 这个awaiter可能是第三方的 没有Executor的概念 这时候 就需要 封装一层
        using AwaiterType =
            decltype(getAwaiter(std::forward<Awaitable>(awaitable)));
        return ViaAsyncAwaiter<std::decay_t<AwaiterType>>(
                    ex, std::forward<Awaitable>(awaitable));
    }
}
