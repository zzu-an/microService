/************************************************************************
 * 文件名：Lazy.hh
 * 
 * 描述：为了降低复杂度 目前不是太想针对外来系统 做适配
 *   - None 
 * 接口：
 *   - None
 ************************************************************************/
#pragma once
#include <coroutine>
#include "./LazyLocalBase.hh"
#include "./Executor.hh"
#include "./DetachedCoroutine.hh"
#include "./Try.hh"
#include "./ViaCoroutine.hh"
#include "log/log_interface.hh"

class LazyPromiseBase;
template <typename T>
class LazyPromise;
// ======================================= awaiter ==============================
struct YieldAwaiter {
    YieldAwaiter(Executor* executor, Slot* slot)
        : _executor(executor), _slot(slot) {}

    bool await_ready() const noexcept {
        return SignalInspector{Terminate}.isChecked(_slot);
    }

    template <typename PromiseType>
    void await_suspend(std::coroutine_handle<PromiseType> handle) {
        static_assert(
            std::is_base_of_v<LazyPromiseBase, PromiseType>,
            "'co_await Yield' is only allowed to be called by Lazy");

        logicAssert(_executor,
                    "Yielding is only meaningful with an executor!");
        
        _executor->schedule(
            std::move(handle),
            static_cast<uint64_t>(Executor::Priority::YIELD));
    }

    void await_resume() const {
        SignalInspector{Terminate}.checkHasCanceled(
            _slot, "async_simple::Yield/SpinLock is canceled!");
    }

    Executor* _executor;
    Slot* _slot;
};

struct FinalAwaiter {
    bool await_ready() const noexcept {return false;}

    template<typename PromiseType>
    auto await_suspend(std::coroutine_handle<PromiseType> h) noexcept {
        static_assert(std::is_base_of_v<LazyPromiseBase,PromiseType>,"协程的Promise 需要继承自 本框架的LazyPromiseBase");
        return h.promise()._continuation;
    }
    void await_resume()noexcept{}
};

/// 对于不可awaitable对象 通过这个对象封装
template <typename T>
struct ReadyAwaiter {
    ReadyAwaiter(T value) : _value(std::move(value)) {}

    bool await_ready() const noexcept { return true; }
    void await_suspend(std::coroutine_handle<void>) const noexcept {}
    T await_resume() noexcept { return std::move(_value); }

    T _value;
};

template <>
struct ReadyAwaiter<void> {
    ReadyAwaiter() {}

    bool await_ready() const noexcept { return true; }
    void await_suspend(std::coroutine_handle<void>) const noexcept {}
    void await_resume() noexcept { return; }
};

struct switch_awaiter {
    Executor* _executor;
    Executor::Context _ctx;

    switch_awaiter(Executor* ex, Executor::Context ctx)
        : _executor(ex), _ctx(ctx) {}

    /// 声明自身具备 Executor 能力，避免被 coAwait 包装成 ViaAsyncAwaiter。
    /// 否则 ViaCoroutine 完成时会通过 FinalAwaiter 把协程 checkin 回原线程，
    /// 导致 switch 切过去的线程又被切回来。 !!!!! 这是框架的善意之举 防止第三方协程无法被转换回原来线程
    auto coAwait(Executor*) { return *this; }

    bool await_ready() const noexcept { return false; }

    // 关键：返回 void 而非 bool
    // void 语义：无论 checkin 是否同步执行了 handle，
    // 协程都已挂起，安全的
    void await_suspend(std::coroutine_handle<> handle) {
        LOG_DEBUG("suspend,{},{},{}",get_os_thread_id(),tls_ctx->thread_id,_ctx->thread_id);
        _executor->checkin(
            handle,
            _ctx
        );
    }

    void await_resume() const noexcept {}
};


/// 管理协程的生命周期 获得结果之后 就销毁
template <typename T>
struct LazyAwaiterBase {
    using Handle = std::coroutine_handle<LazyPromise<T>>;
    Handle _handle;

    LazyAwaiterBase(LazyAwaiterBase& other) = delete;
    LazyAwaiterBase& operator=(LazyAwaiterBase& other) = delete;

    LazyAwaiterBase(LazyAwaiterBase&& other)
        : _handle(std::exchange(other._handle, nullptr)) {}

    LazyAwaiterBase& operator=(LazyAwaiterBase&& other) {
        // swap自己会处理 赋值给自己的情况
        std::swap(_handle, other._handle);
        return *this;
    }

    LazyAwaiterBase(Handle coro) : _handle(coro) {}

    ~LazyAwaiterBase() {
        if (_handle) {
            _handle.destroy();
            _handle = nullptr;
        }
    }

    bool await_ready() const noexcept { return false; }

    auto awaitResume() {
        /// NOTE: 需要显式析构
        if constexpr (std::is_void_v<T>) {
            _handle.promise().result(); // 检查是否有异常 如果有重新抛出（rethrow）到当前协程的上下文中
            _handle.destroy();
            _handle = nullptr;
        }else {
            auto r = std::move(_handle.promise()).result();
            _handle.destroy();
            _handle = nullptr;
            return r;
        }
    }
    Try<T> awaitResumeTry() noexcept {
        Try<T> ret = _handle.promise().tryResult();
        _handle.destroy();
        _handle = nullptr;
        return ret;
    }
};

/*
├───────────────────────┼───────────────┼────────────┼─────────────────────────────┤
  │ co_await              │ 父协程线程    │ 直接返回值 │ 否（继承父协程的 executor） │
  ├───────────────────────┼───────────────┼────────────┼─────────────────────────────┤
  │ start(cb)             │ 当前线程      │ 回调       │ 否                          │
  ├───────────────────────┼───────────────┼────────────┼─────────────────────────────┤
  │ via(ex).start(cb)     │ Executor 线程 │ 回调       │ 是                          │
  ├───────────────────────┼───────────────┼────────────┼─────────────────────────────┤
  │ via(ex).detach()      │ Executor 线程 │ 丢弃       │ 是                          │
  ├───────────────────────┼───────────────┼────────────┼─────────────────────────────┤
  │ directlyStart(cb, ex) │ 当前线程      │ 回调       │ 否（但绑定 ex）             │
  ├───────────────────────┼───────────────┼────────────┼─────────────────────────────┤
  │ syncAwait             │ 阻塞当前线程  │ 同步返回   │ 否
 */

// ======================================= 空定义 =================================
/// 暂停当前协程 返回控制权
struct Yield {};

/// 协程转移时 负责传输的数据载体
template <typename T = LazyLocalBase>
struct CurrentLazyLocals {};

/// 返回当前Lazy拥有的Slot
struct CurrentSlot {};

/// 禁止捕获信号 在当前Lazy
struct ForbidSignal{};

struct CurrentExecutor{};
// ======================================= 具体定义 =================================
template <typename T>
class Lazy;

/// promise基类 负责定义成员变量
class LazyPromiseBase {
public:
    std::coroutine_handle<> _continuation;
    Executor* _executor;
    LazyLocalBase* _lazy_local;
public:
    LazyPromiseBase() noexcept : _executor(nullptr), _lazy_local(nullptr) {}
    std::suspend_always initial_suspend() noexcept { return {}; }
    FinalAwaiter final_suspend() noexcept { return {}; }

    /// 转换为awaitable
    template <typename Awaitable>
    decltype(auto) await_transform(Awaitable&& awaitable);
    
    auto await_transform(CurrentExecutor);
    template <typename T>
    auto await_transform(CurrentLazyLocals<T>);
    auto await_transform(CurrentSlot);
    auto await_transform(ForbidSignal);
    auto await_transform(Yield);
};

inline auto LazyPromiseBase::await_transform(CurrentExecutor) {
    return ReadyAwaiter<Executor*>(_executor);
}

template <typename T>
auto LazyPromiseBase::await_transform(CurrentLazyLocals<T>) {
    return ReadyAwaiter<T*>(_lazy_local ? dynamicCast<T>(_lazy_local) : nullptr);
}

inline auto LazyPromiseBase::await_transform(CurrentSlot) {
    return ReadyAwaiter<Slot*>(_lazy_local ? _lazy_local->getSlot() : nullptr);
}

inline auto LazyPromiseBase::await_transform(ForbidSignal) {
    if (_lazy_local) {
        _lazy_local->forbidSignal();
    }
    return ReadyAwaiter<void>();
}

inline auto LazyPromiseBase::await_transform(Yield) {
    return YieldAwaiter(_executor,_lazy_local ? _lazy_local->getSlot() : nullptr);
}

/// 保存返回值 与 异常
template<typename T>
class LazyPromise : public LazyPromiseBase {
public:
#if defined(__clang__)
#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Wgnu-alignof-expression"
    static_assert(alignof(T) <= alignof(std::max_align_t),
                  "this doesn't allow Lazy with over aligned object");
#endif

    LazyPromise() noexcept{}
    ~LazyPromise() noexcept{}

    Lazy<T> get_return_object() noexcept;
    static Lazy<T> get_return_object_on_allocation_failure() noexcept;


    /// 1. 条件异常:函数是否可能异常 省去 异常捕获的栈展开准备
    /// 2. 约束:是否可转换构造
    /// 3. 完美转发
    template<typename V>
    void return_value(V&& value)
        noexcept(std::is_nothrow_constructible_v<T,V&&>)
        requires std::is_convertible_v<V&&,T>
    {
        _value.template emplace<T>(std::forward<V>(value));
    }

    void unhandled_exception() noexcept {
        _value.template emplace<std::exception_ptr>(std::current_exception());
    }

    T& result() & {
        if (std::holds_alternative<std::exception_ptr>(_value))
            AS_UNLIKELY {
                std::rethrow_exception(std::get<std::exception_ptr>(_value));
            }
        assert(std::holds_alternative<T>(_value));
        return std::get<T>(_value);
    }

    T&& result() && {
        if (std::holds_alternative<std::exception_ptr>(_value))
            AS_UNLIKELY {
                std::rethrow_exception(std::get<std::exception_ptr>(_value));
            }
        assert(std::holds_alternative<T>(_value));
        return std::move(std::get<T>(_value));
    }

    Try<T> tryResult() noexcept {
        if (std::holds_alternative<std::exception_ptr>(_value))
            AS_UNLIKELY { return Try<T>(std::get<std::exception_ptr>(_value)); }
        else {
            assert(std::holds_alternative<T>(_value));
            return Try<T>(std::move(std::get<T>(_value)));
        }
    }

    std::variant<std::monostate, T, std::exception_ptr> _value;
};

template <>
class LazyPromise<void> : public LazyPromiseBase {
public:
    LazyPromise() noexcept {}
    ~LazyPromise() noexcept {}

    Lazy<void> get_return_object() noexcept;
    static Lazy<void> get_return_object_on_allocation_failure() noexcept;

    void return_void() noexcept {}
    void unhandled_exception() noexcept {
        _exception = std::current_exception();
    }

    void result() {
        if (_exception != nullptr)
            AS_UNLIKELY { std::rethrow_exception(_exception); }
    }
    Try<void> tryResult() noexcept { return Try<void>(_exception); }

public:
    std::exception_ptr _exception{nullptr};
};

template<typename T,typename CB>
concept isLazyCallback = std::is_invocable_v<CB,Try<T>>;

template<typename T,bool reschedule>
class LazyBase {
public:
    using promise_type = LazyPromise<T>;
    using Handle = std::coroutine_handle<promise_type>;
    using ValueType = T;

    struct AwaiterBase : public LazyAwaiterBase<T> {
        using Base = LazyAwaiterBase<T>;
        AwaiterBase(Handle coro) : Base(coro) {}

        template<typename PromiseType>
        AS_INLINE auto await_suspend(std::coroutine_handle<PromiseType> continuation) noexcept(!reschedule) {
            static_assert(
                std::is_base_of_v<LazyPromiseBase, PromiseType> ||
                    std::is_same_v<DetachedCoroutine::promise_type,
                                   PromiseType>,
                "'co_await Lazy' is only allowed to be called by Lazy or "
                "DetachedCoroutine");

            this->_handle.promise()._continuation = continuation;
            if constexpr (std::is_base_of<LazyPromiseBase,PromiseType>::value) {
                LazyLocalBase*& local = this->_handle.promise()._lazy_local;
                if (local == nullptr)
                    local = continuation.promise()._lazy_local;
            }
            return awaitSuspendImpl();
        }

        auto awaitSuspendImpl() noexcept(!reschedule) {
            if constexpr (reschedule) {
                // executor schedule performed
                auto& pr = this->_handle.promise();
                logicAssert(pr._executor, "RescheduleLazy need executor");
                LOG_DEBUG("开始随机执行协程");
                pr._executor->schedule(this->_handle,static_cast<uint64_t>(Executor::Priority::YIELD));
            } else {
                return this->_handle;   
            }
        }
    };

    struct TryAwaiter : public AwaiterBase {
        TryAwaiter(Handle coro) : AwaiterBase(coro) {}
        AS_INLINE Try<T> await_resume() noexcept {
            return AwaiterBase::awaitResumeTry();
        };

        auto coAwait(Executor* ex) {
            if constexpr (reschedule) {
                logicAssert(false,
                            "RescheduleLazy should be only allowed in "
                            "DetachedCoroutine");
            }
            // derived lazy inherits executor
            this->_handle.promise()._executor = ex;
            return std::move(*this);
        }
    };

    struct ValueAwaiter : public AwaiterBase {
        ValueAwaiter(Handle coro) : AwaiterBase(coro) {}
        AS_INLINE T await_resume() { return AwaiterBase::awaitResume(); }
    };
public:
    ~LazyBase() {
        if (_coro) {
            _coro.destroy();
            _coro = nullptr;
        }
    };

    explicit LazyBase(Handle coro) noexcept : _coro(coro) {}
    LazyBase(LazyBase&& other) noexcept : _coro(std::move(other._coro)) {
        other._coro = nullptr;
    }

    LazyBase(const LazyBase&) = delete;
    LazyBase& operator=(const LazyBase&) = delete;

    Executor* getExecutor() { return _coro.promise()._executor; }

    template <typename F>
    void start(F&& callback) requires(isLazyCallback<T, F>) {
        logicAssert(this->_coro.operator bool(),
                    "Lazy do not have a coroutine_handle "
                    "Maybe the allocation failed or you're using a used Lazy");

        // callback should take a single Try<T> as parameter, return value will
        // be ignored. a detached coroutine will not suspend at initial/final
        // suspend point.
        auto launchCoro = [](LazyBase lazy,
                             std::decay_t<F> cb) -> DetachedCoroutine {
            cb(co_await lazy.coAwaitTry());
        };
        [[maybe_unused]] auto detached =
            launchCoro(std::move(*this), std::forward<F>(callback));
    }

    bool isReady() const { return !_coro || _coro.done(); }

    auto operator co_await() {
        return ValueAwaiter(std::exchange(_coro, nullptr));
    }

    auto coAwaitTry() { return TryAwaiter(std::exchange(_coro, nullptr)); }
protected:
    Handle _coro;
};

template<typename T>
class RescheduleLazy;

template<typename T>
concept isDerivedFromLazyLocal = std::is_base_of_v<LazyLocalBase,T> &&
    (
        std::is_same_v<LazyLocalBase,T> ||
        requires (const T* base){
            {T::classof(base)} -> std::same_as<bool>;
        }
    );
/// 是LazyLocalBase本身 或者 是LazyLocalBase的子类 但是需要提供 classof静态方法

inline void moveSlotFromContinuation(LazyLocalBase* nowLocal,
                                     LazyLocalBase* preLocal) {
    if (preLocal) {
        /// FIXME: 这里目前只允许LazyLocalBase 自定义类型不行 很奇怪！！！
        if (preLocal->getTypeTag() == nullptr && preLocal->getSlot() &&
            nowLocal->getSlot() == nullptr) {
            nowLocal->_slot = std::move(preLocal->_slot);
            } else {
                logicAssert(false, "we dont allowed set lazy local twice");
            }
    }
}

template<typename T>
class [[nodiscard]] CORO_ONLY_DESTROY_WHEN_DONE ELIDEABLE_AFTER_AWAIT Lazy : public LazyBase<T,false>{
    using Base = LazyBase<T, false>;

    /// TODO: 找时间理解一下
    template <isDerivedFromLazyLocal LazyLocal>
    static Lazy<T> setLazyLocalImpl(Lazy<T> self, LazyLocal local) {
        moveSlotFromContinuation(&local, co_await CurrentLazyLocals{});
        self._coro.promise()._lazy_local = &local;
        co_return co_await std::move(self);
    }

    template <isDerivedFromLazyLocal LazyLocal>
    static Lazy<T> setLazyLocalImpl(Lazy<T> self,
                                    std::unique_ptr<LazyLocal> local) {
        moveSlotFromContinuation(local.get(),
                                         co_await CurrentLazyLocals{});
        self._coro.promise()._lazy_local = local.get();
        co_return co_await std::move(self);
    }

    template <isDerivedFromLazyLocal LazyLocal>
    static Lazy<T> setLazyLocalImpl(Lazy<T> self,
                                    std::shared_ptr<LazyLocal> local) {
        moveSlotFromContinuation(local.get(),
                                         co_await CurrentLazyLocals{});
        self._coro.promise()._lazy_local = local.get();
        co_return co_await std::move(self);
    }

public:
    using Base::Base;
    RescheduleLazy<T> via(Executor* ex) && {
        logicAssert(this->_coro.operator bool(),
                    "Lazy do not have a coroutine_handle "
                    "Maybe the allocation failed or you're using a used Lazy");
        this->_coro.promise()._executor = ex;
        return RescheduleLazy<T>(std::exchange(this->_coro, nullptr));
    }

    [[deprecated]] Lazy<T> setEx(Executor* ex) && {
        logicAssert(this->_coro.operator bool(),
                    "Lazy do not have a coroutine_handle "
                    "Maybe the allocation failed or you're using a used Lazy");
        this->_coro.promise()._executor = ex;
        return Lazy<T>(std::exchange(this->_coro, nullptr));
    }

    template <isDerivedFromLazyLocal LazyLocal = LazyLocalBase>
    Lazy<T> setLazyLocal(std::unique_ptr<LazyLocal> base) && {
        logicAssert(this->_coro.operator bool(),
                    "Lazy do not have a coroutine_handle "
                    "Maybe the allocation failed or you're using a used Lazy");
        return setLazyLocalImpl(std::move(*this), std::move(base));
    }

    template <isDerivedFromLazyLocal LazyLocal = LazyLocalBase>
    Lazy<T> setLazyLocal(std::shared_ptr<LazyLocal> base) && {
        logicAssert(this->_coro.operator bool(),
                    "Lazy do not have a coroutine_handle "
                    "Maybe the allocation failed or you're using a used Lazy");
        return setLazyLocalImpl(std::move(*this), std::move(base));
    }

    template <isDerivedFromLazyLocal LazyLocal = LazyLocalBase,
              typename... Args>
    Lazy<T> setLazyLocal(Args&&... args) && {
        logicAssert(this->_coro.operator bool(),
                    "Lazy do not have a coroutine_handle "
                    "Maybe the allocation failed or you're using a used Lazy");
        if constexpr (std::is_move_constructible_v<LazyLocal>) {
            return setLazyLocalImpl<LazyLocal>(
                std::move(*this), LazyLocal{std::forward<Args>(args)...});
        } else {
            return setLazyLocalImpl<LazyLocal>(
                std::move(*this),
                std::make_unique<LazyLocal>(std::forward<Args>(args)...));
        }
    }

    using Base::start;

    // Bind an executor and start coroutine without scheduling immediately.
    template <typename F>
    void directlyStart(F&& callback, Executor* executor) requires(
        isLazyCallback<T, F>) {
        this->_coro.promise()._executor = executor;
        return start(std::forward<F>(callback));
    }

    auto coAwait(Executor* ex) {
        logicAssert(this->_coro.operator bool(),
                    "Lazy do not have a coroutine_handle "
                    "Maybe the allocation failed or you're using a used Lazy");

        // derived lazy inherits executor
        this->_coro.promise()._executor = ex;
        return typename Base::ValueAwaiter(std::exchange(this->_coro, nullptr));
    }
private:
    friend class RescheduleLazy<T>;
};

template <typename T = void>
class [[nodiscard]] RescheduleLazy
    : public LazyBase<T, /*reschedule=*/true> {
        using Base = LazyBase<T, true>;

        public:
        void detach() {
            this->start([](auto&& t) {
                if (t.hasError()) {
                    std::rethrow_exception(t.getException());
                }
            });
        }

        [[deprecated(
            "RescheduleLazy should be only allowed in DetachedCoroutine")]] auto
        operator co_await() {
            return Base::operator co_await();
        }

        private:
        using Base::Base;
    };

template <typename T>
inline Lazy<T> LazyPromise<T>::get_return_object() noexcept {
    return Lazy<T>(Lazy<T>::Handle::from_promise(*this));
}

inline Lazy<void> LazyPromise<void>::get_return_object() noexcept {
    return Lazy<void>(Lazy<void>::Handle::from_promise(*this));
}

template <typename T>
inline Lazy<T>
LazyPromise<T>::get_return_object_on_allocation_failure() noexcept {
    return Lazy<T>(typename Lazy<T>::Handle(nullptr));
}

inline Lazy<void>
LazyPromise<void>::get_return_object_on_allocation_failure() noexcept {
    return Lazy<void>(Lazy<void>::Handle(nullptr));
}

template <typename Awaitable>
decltype(auto) LazyPromiseBase::await_transform(Awaitable&& awaitable) {
    return coAwait(_executor, std::forward<Awaitable>(awaitable));
}