/************************************************************************
 * 文件名：Collect.hh
 * 
 * 描述：
 *   - None 
 * 接口：
 *   - None
 ************************************************************************/
#pragma once
#include <array>
#include <exception>
#include <memory>
#include <type_traits>
#include <utility>
#include <variant>
#include <vector>
#include "Signal.hh"
#include "Try.hh"
#include "countEvent.hh"
#include "Lazy.hh"

/*
 *Note 变参构造学习
// convert: 用 if constexpr 做编译期分支
template <typename T>
std::string convert(const T&) {
    if constexpr (std::is_same_v<std::decay_t<T>, bool>) {
        return "bool";
    } else if constexpr (std::is_same_v<std::decay_t<T>, int>) {
        return "int";
    } else if constexpr (std::is_same_v<std::decay_t<T>, float>) {
        return "float";
    } else if constexpr (std::is_same_v<std::decay_t<T>, std::string>) {
        return "string";
    } else {
        return "unknown";
    }
}


template <typename ... Ts>
struct Para{

    using input_type = std::variant<Ts ...>;
    Para(Ts ... v)
    :_value(std::move(v)...){}

    template<size_t ... index>
    void func_impl(std::index_sequence<index ...>){
        ([&](){
            // input_type t = std::get<index>(_value);
            auto& element = std::get<index>(_value);
            // 构造 variant（隐式转换）
            input_type t = element;
            std::cout<< index <<" : "<< convert(element) <<" " << element <<std::endl;
        }(),...);
    }

    void func(){
        func_impl(std::make_index_sequence<sizeof...(Ts)>{});
    }

    std::vector<input_type> inputs;
    std::tuple<Ts ...> _value;
};





// 相同类型不会报错 但是构造的时候 如果选择不出来 就报错 此时需制定构造位置
// 读取也不会报错
int main() {

    std::variant<int,float> rr = 1;
    switch (rr.index()) {
        case 0:{
            std::cout<< std::get<0>(rr) <<std::endl;
            break;
        }
        case 1:{
            std::cout<< std::get<1>(rr) <<std::endl;
        }
    }


    Para<int,std::string,float> a = {1,"daw",1.2};
    a.func();
    return 0;
}
 */

/*
  ┌────────────────────────┬───────────────────────────────────────────────────────────────────────────────────────────────────────────────────────────────┐
  │          类型          │                                                             说明                                                              │
  ├────────────────────────┼───────────────────────────────────────────────────────────────────────────────────────────────────────────────────────────────┤
  │ CollectAnyResult<T>    │ collectAny 的结果包装，包含 _idx（完成的任务索引）和 _value（Try<T>），提供 index()、hasError()、getException()、value() 方法 │
  ├────────────────────────┼───────────────────────────────────────────────────────────────────────────────────────────────────────────────────────────────┤
  │ CollectAnyResult<void> │ void 特化版本                                                                                                                 │
  └────────────────────────┴───────────────────────────────────────────────────────────────────────────────────────────────────────────────────────────────┘

  核心协程函数（均为 co_await 可用）

  collectAll — 等待所有任务完成（单线程执行）

  ┌────────────────────────────────────────┬─────────────────────────┐
  │                  签名                  │        返回类型         │
  ├────────────────────────────────────────┼─────────────────────────┤
  │ collectAll(vector<LazyType<T>>)        │ Lazy<vector<Try<T>>>    │
  ├────────────────────────────────────────┼─────────────────────────┤
  │ collectAll(LazyType<Ts>...) (variadic) │ Lazy<tuple<Try<Ts>...>> │
  └────────────────────────────────────────┴─────────────────────────┘

  collectAllPara — 等待所有任务完成（并行执行，通过 executor 调度）

  ┌────────────────────────────────────────────┬─────────────────────────┐
  │                    签名                    │        返回类型         │
  ├────────────────────────────────────────────┼─────────────────────────┤
  │ collectAllPara(vector<LazyType<T>>)        │ Lazy<vector<Try<T>>>    │
  ├────────────────────────────────────────────┼─────────────────────────┤
  │ collectAllPara(LazyType<Ts>...) (variadic) │ Lazy<tuple<Try<Ts>...>> │
  └────────────────────────────────────────────┴─────────────────────────┘

  collectAny — 等待任意一个任务完成

  ┌────────────────────────────────────────┬───────────────────────────┐
  │                  签名                  │         返回类型          │
  ├────────────────────────────────────────┼───────────────────────────┤
  │ collectAny(vector<LazyType<T>>)        │ Lazy<CollectAnyResult<T>> │
  ├────────────────────────────────────────┼───────────────────────────┤
  │ collectAny(LazyType<Ts>...) (variadic) │ Lazy<variant<Try<Ts>...>> │
  └────────────────────────────────────────┴───────────────────────────┘

  collectAllWindowed — 分批等待，控制最大并发数（单线程）

  collectAllWindowed(maxConcurrency, yield, vector<LazyType<T>>) → Lazy<vector<Try<T>>>

  collectAllWindowedPara — 分批等待，控制最大并发数（并行）

  collectAllWindowedPara(maxConcurrency, yield, vector<LazyType<T>>) → Lazy<vector<Try<T>>>
 */

/*
 * Copyright (c) 2022, Alibaba Group Holding Limited;
 *
 * Licensed under the Apache License, Version 2.0 (the "License");
 * you may not use this file except in compliance with the License.
 * You may obtain a copy of the License at
 *
 *     http://www.apache.org/licenses/LICENSE-2.0
 *
 * Unless required by applicable law or agreed to in writing, software
 * distributed under the License is distributed on an "AS IS" BASIS,
 * WITHOUT WARRANTIES OR CONDITIONS OF ANY KIND, either express or implied.
 * See the License for the specific language governing permissions and
 * limitations under the License.
 */


// collectAll types
// auto [x, y] = co_await collectAll(IntLazy, FloatLazy);
// auto [x, y] = co_await collectAllPara(IntLazy, FloatLazy);
// std::vector<Try<int>> = co_await collectAll(std::vector<intLazy>);
// std::vector<Try<int>> = co_await collectAllPara(std::vector<intLazy>);
// std::vector<Try<int>> = co_await collectAllWindowed(maxConcurrency, yield,
// std::vector<intLazy>); std::vector<Try<int>> = co_await
// collectAllWindowedPara(maxConcurrency, yield, std::vector<intLazy>);



template <typename T>
struct CollectAnyResult {
    CollectAnyResult() : _idx(static_cast<size_t>(-1)), _value() {}
    CollectAnyResult(size_t idx, std::add_rvalue_reference_t<T> value)
        : _idx(idx), _value(std::move(value)) {}

    CollectAnyResult(const CollectAnyResult&) = delete;
    CollectAnyResult& operator=(const CollectAnyResult&) = delete;
    CollectAnyResult& operator=(CollectAnyResult&& other) {
        _idx = std::move(other._idx);
        _value = std::move(other._value);
        other._idx = static_cast<size_t>(-1);
        return *this;
    }
    CollectAnyResult(CollectAnyResult&& other)
        : _idx(std::move(other._idx)), _value(std::move(other._value)) {
        other._idx = static_cast<size_t>(-1);
    }

    size_t _idx;
    Try<T> _value;

    size_t index() const { return _idx; }

    bool hasError() const { return _value.hasError(); }
    // Require hasError() == true. Otherwise it is UB to call
    // this method.
    std::exception_ptr getException() const { return _value.getException(); }

    // Require hasError() == false. Otherwise it is UB to call
    // value() method.
#if __cpp_explicit_this_parameter >= 202110L
    template <class Self>
    auto&& value(this Self&& self) {
        return std::forward<Self>(self)._value.value();
    }
#else
    const T& value() const& { return _value.value(); }
    T& value() & { return _value.value(); }
    T&& value() && { return std::move(_value).value(); }
    const T&& value() const&& { return std::move(_value).value(); }
#endif
};

template <>
struct CollectAnyResult<void> {
    CollectAnyResult() : _idx(static_cast<size_t>(-1)), _value() {}
    CollectAnyResult(size_t idx) : _idx(idx) {}

    CollectAnyResult(const CollectAnyResult&) = delete;
    CollectAnyResult& operator=(const CollectAnyResult&) = delete;
    CollectAnyResult& operator=(CollectAnyResult&& other) {
        _idx = std::move(other._idx);
        _value = std::move(other._value);
        other._idx = static_cast<size_t>(-1);
        return *this;
    }
    CollectAnyResult(CollectAnyResult&& other)
        : _idx(std::move(other._idx)), _value(std::move(other._value)) {
        other._idx = static_cast<size_t>(-1);
    }

    size_t _idx;
    Try<void> _value;

    size_t index() const { return _idx; }

    bool hasError() const { return _value.hasError(); }
    // Require hasError() == true. Otherwise it is UB to call
    // this method.
    std::exception_ptr getException() const { return _value.getException(); }
};

template <typename LazyType, typename InAlloc>
struct CollectAnyAwaiter {
    using ValueType = typename LazyType::ValueType;
    using ResultType = CollectAnyResult<ValueType>;

    CollectAnyAwaiter(Slot* slot, Signal Signal,
                      std::vector<LazyType, InAlloc>&& input)
        : _slot(slot),
          _SignalType(Signal),
          _result(nullptr),
          _input(std::move(input)) {}

    CollectAnyAwaiter(const CollectAnyAwaiter&) = delete;
    CollectAnyAwaiter& operator=(const CollectAnyAwaiter&) = delete;
    CollectAnyAwaiter(CollectAnyAwaiter&& other)
        : _slot(other._slot),
          _SignalType(other._SignalType),
          _result(std::move(other._result)),
          _input(std::move(other._input)) {}

    bool await_ready() const noexcept {
        return _input.empty() || SignalInspector{Terminate}.isChecked(_slot);
    }

    bool await_suspend(std::coroutine_handle<> continuation) {
        auto promise_type =
            std::coroutine_handle<LazyPromiseBase>::from_address(
                continuation.address())
                .promise();

        auto executor = promise_type._executor;

        // Make local copies to shared_ptr to avoid deleting objects too early
        // if coroutine resume before this function.
        auto input = std::move(_input);
        auto event = std::make_shared<CountEvent>(input.size() + 1);
        auto signalSet = SignalSet::create();
        if (_slot)
            _slot->chainedSignal(signalSet.get());
        if (!SignalInspector{Terminate}.bind(
                _slot, [c = continuation, e = event, size = input.size()](
                           Signal type, SignalSet*) mutable {
                    auto count = e->downCount();
                    if (count == size + 1) {
                        c.resume();
                    }
                })) {  // has canceled
            return false;
        }

        for (size_t i = 0; i < input.size(); ++i) {
            if (!input[i]._coro.promise()._executor) {
                input[i]._coro.promise()._executor = executor;
            }
            std::unique_ptr<LazyLocalBase> local;
            local = std::make_unique<LazyLocalBase>(signalSet.get());
            input[i]._coro.promise()._lazy_local = local.get();
            input[i].start(
                [this, i, size = input.size(), c = continuation, e = event,
                 local = std::move(local)](Try<ValueType>&& result) mutable {
                    assert(e != nullptr);
                    auto count = e->downCount();
                    // n+1: n coro + 1 cancel handler
                    if (count == size + 1) {
                        _result = std::make_unique<ResultType>();
                        _result->_idx = i;
                        _result->_value = std::move(result);
                        if (auto ptr = local->getSlot(); ptr) {
                            ptr->signalSet()->emits(_SignalType);
                        }
                        c.resume();
                    }
                });
        }  // end for
        return true;
    }
    auto await_resume() {
        SignalInspector{Terminate}.checkHasCanceled(
            _slot, "CollectAny is canceled!");
        if (_result == nullptr) {
            return ResultType{};
        }
        return std::move(*_result);
    }

    Slot* _slot;
    Signal _SignalType;
    std::unique_ptr<ResultType> _result;
    std::vector<LazyType, InAlloc> _input;
};

template <template <typename> typename LazyType, typename... Ts>
struct CollectAnyVariadicAwaiter {
    using ResultType = std::variant<Try<Ts>...>;
    using InputType = std::tuple<LazyType<Ts>...>;

    CollectAnyVariadicAwaiter(Slot* slot, Signal Signal,
                              LazyType<Ts>&&... inputs)
        : _slot(slot),
          _SignalType(Signal),
          _input(std::make_unique<InputType>(std::move(inputs)...)),
          _result(nullptr) {}

    CollectAnyVariadicAwaiter(Slot* slot, Signal Signal,
                              InputType&& inputs)
        : _slot(slot),
          _SignalType(Signal),
          _input(std::make_unique<InputType>(std::move(inputs))),
          _result(nullptr) {}

    CollectAnyVariadicAwaiter(const CollectAnyVariadicAwaiter&) = delete;
    CollectAnyVariadicAwaiter& operator=(const CollectAnyVariadicAwaiter&) =
        delete;
    CollectAnyVariadicAwaiter(CollectAnyVariadicAwaiter&& other)
        : _slot(other._slot),
          _SignalType(other._SignalType),
          _input(std::move(other._input)),
          _result(std::move(other._result)) {}

    bool await_ready() const noexcept {
        return SignalInspector{Terminate}.isChecked(_slot);
    }

    template <size_t... index>
    bool await_suspend_impl(std::index_sequence<index...>,
                            std::coroutine_handle<> continuation) {
        auto promise_type =
            std::coroutine_handle<LazyPromiseBase>::from_address(
                continuation.address())
                .promise();
        auto executor = promise_type._executor;

        // Make local copies to avoid deleting objects too early
        // if coroutine resume before this function.
        auto input = std::move(_input);

        auto event = std::make_shared<CountEvent>(
            std::tuple_size<InputType>() + 1);
        auto signalSet = SignalSet::create();
        if (_slot)
            _slot->chainedSignal(signalSet.get());
        if (!SignalInspector{Terminate}.bind(
                _slot, [c = continuation, e = event](Signal type,
                                                     Signal*) mutable {
                    auto count = e->downCount();
                    if (count == std::tuple_size<InputType>() + 1) {
                        c.resume();
                    }
                })) {  // has canceled
            return false;
        }
        (
            [&]() {
                auto& element = std::get<index>(*input);
                if (!element._coro.promise()._executor) {
                    element._coro.promise()._executor = executor;
                }
                std::unique_ptr<LazyLocalBase> local;
                local = std::make_unique<LazyLocalBase>(signalSet.get());
                element._coro.promise()._lazy_local = local.get();
                element.start(
                    [this, c = continuation, e = event,
                     local = std::move(local)](
                        std::variant_alternative_t<index, ResultType>&&
                            res) mutable {
                        auto count = e->downCount();
                        // n+1: n coro + 1 cancel handler
                        if (count == std::tuple_size<InputType>() + 1) {
                            _result = std::make_unique<ResultType>(
                                std::in_place_index_t<index>(), std::move(res));
                            if (auto ptr = local->getSlot(); ptr) {
                                ptr->signalSet()->emits(_SignalType);
                            }
                            c.resume();
                        }
                    });
            }(),
            ...);
        return true;
    }

    bool await_suspend(std::coroutine_handle<> continuation) {
        return await_suspend_impl(std::make_index_sequence<sizeof...(Ts)>{},
                                  std::move(continuation));
    }

    auto await_resume() {
        SignalInspector{Terminate}.checkHasCanceled(
            _slot, "CollectAny is canceled!");
        return std::move(*_result);
    }

    Slot* _slot;
    Signal _SignalType;
    std::unique_ptr<std::tuple<LazyType<Ts>...>> _input;
    std::unique_ptr<ResultType> _result;
};

template <typename T, typename InAlloc>
struct SimpleCollectAnyAwaitable {
    using ValueType = T;
    using LazyType = Lazy<T>;
    using VectorType = std::vector<LazyType, InAlloc>;

    Slot* _slot;
    Signal _SignalType;
    VectorType _input;

    SimpleCollectAnyAwaitable(Slot* slot, Signal Signal,
                              std::vector<LazyType, InAlloc>&& input)
        : _slot(slot), _SignalType(Signal), _input(std::move(input)) {}

    auto coAwait(Executor* ex) {
        return CollectAnyAwaiter<LazyType, InAlloc>(_slot, _SignalType,
                                                    std::move(_input));
    }
};

template <template <typename> typename LazyType, typename... Ts>
struct SimpleCollectAnyVariadicAwaiter {
    using InputType = std::tuple<LazyType<Ts>...>;

    Slot* _slot;
    Signal _SignalType;
    InputType _inputs;

    SimpleCollectAnyVariadicAwaiter(Slot* slot, Signal Signal,
                                    LazyType<Ts>&&... inputs)
        : _slot(slot), _SignalType(Signal), _inputs(std::move(inputs)...) {}

    auto coAwait(Executor* ex) {
        return CollectAnyVariadicAwaiter<LazyType, Ts...>(_slot, _SignalType,
                                                          std::move(_inputs));
    }
};

template <class Container, typename OAlloc, bool Para = false>
struct CollectAllAwaiter {
    using ValueType = typename Container::value_type::ValueType;

    CollectAllAwaiter(Slot* slot, Signal Signal, Container&& input,
                      OAlloc outAlloc)
        : _slot(slot),
          _SignalType(Signal),
          _input(std::move(input)),
          _output(outAlloc),
          _event(_input.size()) {
        _output.resize(_input.size());
    }
    CollectAllAwaiter(CollectAllAwaiter&& other) = default;

    CollectAllAwaiter(const CollectAllAwaiter&) = delete;
    CollectAllAwaiter& operator=(const CollectAllAwaiter&) = delete;

    inline bool await_ready() const noexcept { return _input.empty(); }
    inline void await_suspend(std::coroutine_handle<> continuation) {
        auto promise_type =
            std::coroutine_handle<LazyPromiseBase>::from_address(
                continuation.address())
                .promise();
        _signalSet = SignalSet::create();
        if (_slot)
            _slot->chainedSignal(_signalSet.get());

        auto executor = promise_type._executor;

        _event.setAwaitingCoro(continuation);
        auto size = _input.size();
        for (size_t i = 0; i < size; ++i) {
            auto& exec = _input[i]._coro.promise()._executor;
            if (exec == nullptr) {
                exec = executor;
            }
            std::unique_ptr<LazyLocalBase> local;
            local = std::make_unique<LazyLocalBase>(_signalSet.get());
            _input[i]._coro.promise()._lazy_local = local.get();
            auto&& func = [this, i, local = std::move(local)]() mutable {
                _input[i].start([this, i, local = std::move(local)](
                                    Try<ValueType>&& result) {
                    _output[i] = std::move(result);
                    std::size_t oldCount;
                    auto size = _input.size();
                    auto signal = _signalSet;
                    auto Signal = _SignalType;
                    auto awaitingCoro = _event.down(oldCount, 1);
                    if (oldCount == size) {
                        signal->emits(Signal);
                    }
                    if (awaitingCoro) {
                        awaitingCoro.resume();
                    }
                });
            };
            if (Para == true && _input.size() > 1) {
                if (exec != nullptr)
                    AS_LIKELY {
                        exec->schedule(std::move(func),{});
                        continue;
                    }
            }
            func();
        }
    }
    inline auto await_resume() { return std::move(_output); }

    Slot* _slot;
    Signal _SignalType;
    Container _input;
    std::vector<Try<ValueType>, OAlloc> _output;
    CountEvent _event;
    std::shared_ptr<SignalSet> _signalSet;
};  // CollectAllAwaiter

template <class Container, typename OAlloc, bool Para = false>
struct SimpleCollectAllAwaitable {
    Slot* _slot;
    Signal _SignalType;
    Container _input;
    OAlloc _out_alloc;

    SimpleCollectAllAwaitable(Slot* slot, Signal Signal,
                              Container&& input, OAlloc out_alloc)
        : _slot(slot),
          _SignalType(Signal),
          _input(std::move(input)),
          _out_alloc(out_alloc) {}

    auto coAwait(Executor* ex) {
        return CollectAllAwaiter<Container, OAlloc, Para>(
            _slot, _SignalType, std::move(_input), _out_alloc);
    }
};  // SimpleCollectAllAwaitable


namespace detail {

template <typename T>
struct is_lazy : std::false_type {};

template <typename T>
struct is_lazy<Lazy<T>> : std::true_type {};

template <bool Para, class Container,
          typename T = typename Container::value_type::ValueType,
          typename OAlloc = std::allocator<Try<T>>>
inline auto collectAllImpl(Slot* slot, Signal Signal, Container input,
                           OAlloc out_alloc = OAlloc()) {
    using LazyType = typename Container::value_type;
    using AT = std::conditional_t<
        is_lazy<LazyType>::value,
        SimpleCollectAllAwaitable<Container, OAlloc, Para>,
        CollectAllAwaiter<Container, OAlloc, Para>>;
    return AT(slot, Signal, std::move(input), out_alloc);
}

template <bool Para, class Container,
          typename T = typename Container::value_type::ValueType,
          typename OAlloc = std::allocator<Try<T>>>
inline auto collectAllWindowedImpl(Slot* slot, Signal Signal,
                                   size_t maxConcurrency,
                                   bool yield /*yield between two batchs*/,
                                   Container input, OAlloc out_alloc = OAlloc())
    -> Lazy<std::vector<Try<T>, OAlloc>> {
    using LazyType = typename Container::value_type;
    using AT = std::conditional_t<
        is_lazy<LazyType>::value,
        SimpleCollectAllAwaitable<Container, OAlloc, Para>,
        CollectAllAwaiter<Container, OAlloc, Para>>;
    std::vector<Try<T>, OAlloc> output(out_alloc);
    output.reserve(input.size());
    size_t input_size = input.size();
    // maxConcurrency == 0;
    // input_size <= maxConcurrency size;
    // act just like CollectAll.
    if (maxConcurrency == 0 || input_size <= maxConcurrency) {
        co_return co_await AT(slot, Signal, std::move(input), out_alloc);
    }
    size_t start = 0;
    while (start < input_size) {
        size_t end = (std::min)(
            input_size,
            start + maxConcurrency);  // Avoid to conflict with Windows macros.
        std::vector<LazyType> tmp_group(
            std::make_move_iterator(input.begin() + start),
            std::make_move_iterator(input.begin() + end));
        start = end;
        for (auto& t :
             co_await AT(slot, Signal, std::move(tmp_group), out_alloc)) {
            output.push_back(std::move(t));
        }
        if (yield) {
            co_await Yield{};
        }
    }
    co_return std::move(output);
}

// variadic collectAll

template <bool Para, template <typename> typename LazyType, typename... Ts>
struct CollectAllVariadicAwaiter {
    using ResultType = std::tuple<Try<Ts>...>;
    using InputType = std::tuple<LazyType<Ts>...>;

    CollectAllVariadicAwaiter(Slot* slot, Signal Signal,
                              LazyType<Ts>&&... inputs)
        : _slot(slot),
          _SignalType(Signal),
          _inputs(std::move(inputs)...),
          _event(sizeof...(Ts)) {}
    CollectAllVariadicAwaiter(Slot* slot, Signal Signal,
                              InputType&& inputs)
        : _slot(slot),
          _SignalType(Signal),
          _inputs(std::move(inputs)),
          _event(sizeof...(Ts)) {}

    CollectAllVariadicAwaiter(const CollectAllVariadicAwaiter&) = delete;
    CollectAllVariadicAwaiter& operator=(const CollectAllVariadicAwaiter&) =
        delete;
    CollectAllVariadicAwaiter(CollectAllVariadicAwaiter&&) = default;

    constexpr bool await_ready() const noexcept { return false; }

    template <size_t... index>
    void await_suspend_impl(std::index_sequence<index...>,
                            std::coroutine_handle<> continuation) {
        _signalSet = SignalSet::create();
        if (_slot)
            _slot->chainedSignal(_signalSet.get());

        auto promise_type =
            std::coroutine_handle<LazyPromiseBase>::from_address(
                continuation.address())
                .promise();

        auto executor = promise_type._executor;

        _event.setAwaitingCoro(continuation);

        // fold expression
        (
            [executor, this](auto& lazy, auto& result) {
                auto& exec = lazy._coro.promise()._executor;
                if (exec == nullptr) {
                    exec = executor;
                }
                std::unique_ptr<LazyLocalBase> local;
                local = std::make_unique<LazyLocalBase>(_signalSet.get());
                lazy._coro.promise()._lazy_local = local.get();
                auto func = [&, local = std::move(local)]() mutable {
                    lazy.start([&, local = std::move(local), this](auto&& res) {
                        result = std::move(res);
                        std::size_t oldCount;
                        auto signal = _signalSet;
                        auto Signal = _SignalType;
                        auto awaitingCoro = _event.down(oldCount, 1);
                        if (oldCount == sizeof...(Ts)) {
                            signal->emits(Signal);
                        }
                        if (awaitingCoro) {
                            awaitingCoro.resume();
                        }
                    });
                };

                if constexpr (Para == true && sizeof...(Ts) > 1) {
                    if (exec != nullptr)
                        AS_LIKELY { exec->schedule(std::move(func),{}); }
                    else
                        AS_UNLIKELY { func(); }
                } else {
                    func();
                }
            }(std::get<index>(_inputs), std::get<index>(_results)),
            ...);
    }

    void await_suspend(std::coroutine_handle<> continuation) {
        await_suspend_impl(std::make_index_sequence<sizeof...(Ts)>{},
                           std::move(continuation));
    }

    auto await_resume() { return std::move(_results); }

    Slot* _slot;
    Signal _SignalType;
    InputType _inputs;
    ResultType _results;
    CountEvent _event;
    std::shared_ptr<SignalSet> _signalSet;
};

template <bool Para, template <typename> typename LazyType, typename... Ts>
struct SimpleCollectAllVariadicAwaiter {
    using InputType = std::tuple<LazyType<Ts>...>;

    SimpleCollectAllVariadicAwaiter(Slot* slot, Signal Signal,
                                    LazyType<Ts>&&... inputs)
        : _slot(slot), _SignalType(Signal), _input(std::move(inputs)...) {}

    auto coAwait(Executor* ex) {
        return CollectAllVariadicAwaiter<Para, LazyType, Ts...>(
            _slot, _SignalType, std::move(_input));
    }

    Slot* _slot;
    Signal _SignalType;
    InputType _input;
};

template <bool Para, template <typename> typename LazyType, typename... Ts>
inline auto collectAllVariadicImpl(Slot* slot, Signal Signal,
                                   LazyType<Ts>&&... awaitables) {
    static_assert(sizeof...(Ts) > 0);
    using AT = std::conditional_t<
        is_lazy<LazyType<void>>::value,
        SimpleCollectAllVariadicAwaiter<Para, LazyType, Ts...>,
        CollectAllVariadicAwaiter<Para, LazyType, Ts...>>;
    return AT(slot, Signal, std::move(awaitables)...);
}

// collectAny
template <typename T, template <typename> typename LazyType,
          typename IAlloc = std::allocator<LazyType<T>>>
inline auto collectAnyImpl(Slot* slot, Signal Signal,
                           std::vector<LazyType<T>, IAlloc> input) {
    using AT =
        std::conditional_t<std::is_same_v<LazyType<T>, Lazy<T>>,
                           SimpleCollectAnyAwaitable<T, IAlloc>,
                           CollectAnyAwaiter<LazyType<T>, IAlloc>>;
    return AT(slot, Signal, std::move(input));
}

// collectAnyVariadic
template <template <typename> typename LazyType, typename... Ts>
inline auto CollectAnyVariadicImpl(Slot* slot, Signal Signal,
                                   LazyType<Ts>&&... inputs) {
    using AT =
        std::conditional_t<is_lazy<LazyType<void>>::value,
                           SimpleCollectAnyVariadicAwaiter<LazyType, Ts...>,
                           CollectAnyVariadicAwaiter<LazyType, Ts...>>;
    return AT(slot, Signal, std::move(inputs)...);
}

}  // namespace detail

template <Signal Signal = Signal::None, typename T,
          template <typename> typename LazyType,
          typename IAlloc = std::allocator<LazyType<T>>>
inline Lazy<CollectAnyResult<typename LazyType<T>::ValueType>>
collectAny(std::vector<LazyType<T>, IAlloc>&& input) {
    auto slot = co_await CurrentSlot{};
    co_return co_await collectAnyImpl(slot, Signal,
                                              std::move(input));
}

template <Signal Signal = Signal::None,
          template <typename> typename LazyType, typename... Ts>
inline Lazy<std::variant<Try<Ts>...>> collectAny(LazyType<Ts>... awaitables) {
    static_assert(sizeof...(Ts), "collectAny need at least one param!");
    auto slot = co_await CurrentSlot{};
    co_return co_await CollectAnyVariadicImpl(slot, Signal,
                                                      std::move(awaitables)...);
}

// The collectAll() function can be used to co_await on a vector of LazyType
// tasks in **one thread**,and producing a vector of Try values containing each
// of the results.
template <Signal Signal = Signal::None, typename T,
          template <typename> typename LazyType,
          typename IAlloc = std::allocator<LazyType<T>>,
          typename OAlloc = std::allocator<Try<T>>>
inline Lazy<std::vector<Try<typename LazyType<T>::ValueType>, OAlloc>>
collectAll(std::vector<LazyType<T>, IAlloc>&& input,
           OAlloc out_alloc = OAlloc()) {
    auto slot = co_await CurrentSlot{};
    co_return co_await collectAllImpl<false>(
        slot, Signal, std::move(input), out_alloc);
}

// Like the collectAll() function above, The collectAllPara() function can be
// used to concurrently co_await on a vector LazyType tasks in executor,and
// producing a vector of Try values containing each of the results.
template <Signal Signal = Signal::None, typename T,
          template <typename> typename LazyType,
          typename IAlloc = std::allocator<LazyType<T>>,
          typename OAlloc = std::allocator<Try<T>>>
inline Lazy<std::vector<Try<typename LazyType<T>::ValueType>, OAlloc>>
collectAllPara(std::vector<LazyType<T>, IAlloc>&& input,
               OAlloc out_alloc = OAlloc()) {
    auto slot = co_await CurrentSlot{};
    co_return co_await collectAllImpl<true>(
        slot, Signal, std::move(input), out_alloc);
}

// This collectAll function can be used to co_await on some different kinds of
// LazyType tasks in one thread,and producing a tuple of Try values containing
// each of the results.
template <Signal Signal = Signal::None,
          template <typename> typename LazyType, typename... Ts>
// The temporary object's life-time which binding to reference(inputs) won't
// be extended to next time of coroutine resume. Just Copy inputs to avoid
// crash.
inline Lazy<std::tuple<Try<typename LazyType<Ts>::ValueType>...>> collectAll(
    LazyType<Ts>... inputs) {
    static_assert(sizeof...(Ts), "collectAll need at least one param!");
    auto slot = co_await CurrentSlot{};
    co_return co_await collectAllVariadicImpl<false>(
        slot, Signal, std::move(inputs)...);
}

// Like the collectAll() function above, This collectAllPara() function can be
// used to concurrently co_await on some different kinds of LazyType tasks in
// executor,and producing a tuple of Try values containing each of the results.
template <Signal Signal = Signal::None,
          template <typename> typename LazyType, typename... Ts>
inline Lazy<std::tuple<Try<typename LazyType<Ts>::ValueType>...>>
collectAllPara(LazyType<Ts>... inputs) {
    static_assert(sizeof...(Ts), "collectAllPara need at least one param!");
    auto slot = co_await CurrentSlot{};
    co_return co_await collectAllVariadicImpl<true>(
        slot, Signal, std::move(inputs)...);
}

// Await each of the input LazyType tasks in the vector, allowing at most
// 'maxConcurrency' of these input tasks to be awaited in one thread. yield is
// true: yield collectAllWindowedPara from thread when a 'maxConcurrency' of
// tasks is done.
template <Signal Signal = Signal::None, typename T,
          template <typename> typename LazyType,
          typename IAlloc = std::allocator<LazyType<T>>,
          typename OAlloc = std::allocator<Try<T>>>
inline Lazy<std::vector<Try<typename LazyType<T>::ValueType>, OAlloc>>
collectAllWindowed(size_t maxConcurrency,
                   bool yield /*yield between two batchs*/,
                   std::vector<LazyType<T>, IAlloc>&& input,
                   OAlloc out_alloc = OAlloc()) {
    auto slot = co_await CurrentSlot{};
    co_return co_await collectAllWindowedImpl<true>(
        slot, Signal, maxConcurrency, yield, std::move(input), out_alloc);
}

// Await each of the input LazyType tasks in the vector, allowing at most
// 'maxConcurrency' of these input tasks to be concurrently awaited at any one
// point in time.
// yield is true: yield collectAllWindowedPara from thread when a
// 'maxConcurrency' of tasks is done.
template <Signal Signal = Signal::None, typename T,
          template <typename> typename LazyType,
          typename IAlloc = std::allocator<LazyType<T>>,
          typename OAlloc = std::allocator<Try<T>>>
inline Lazy<std::vector<Try<typename LazyType<T>::ValueType>, OAlloc>>
collectAllWindowedPara(size_t maxConcurrency,
                       bool yield /*yield between two batchs*/,
                       std::vector<LazyType<T>, IAlloc>&& input,
                       OAlloc out_alloc = OAlloc()) {
    auto slot = co_await CurrentSlot{};
    co_return co_await collectAllWindowedImpl<false>(
        slot, Signal, maxConcurrency, yield, std::move(input), out_alloc);
}

