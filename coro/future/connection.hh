/************************************************************************
 * 文件名：connection.hh
 * 
 * 描述：
 *   - None 
 * 接口：
 *   - None
 ************************************************************************/
#pragma once
#include <coroutine>



#include "socket/handler.hh"
#include "util/common.hh"
#include "util/commonMicro.hh"

class Executor;
template <typename T>
concept HasReadWriteHandle = requires(T t, std::coroutine_handle<> h) {
    { t.enabled_read_event(h) }->std::same_as<void>;
};


template<HasReadWriteHandle T>

struct ReadAwaiter {
    static_assert(std::is_base_of_v<Handler,std::decay_t<T>>,"ReadAwaiter应该继承Handler");

    T& conn_;
    explicit ReadAwaiter(T& conn)
        : conn_(conn) {}
    bool await_ready() const noexcept {
        return false;
    }

    void await_suspend( std::coroutine_handle<> h ) {
        conn_.enabled_read_event(h);
    };

    void await_resume() const noexcept {}

    auto coAwait(Executor*) {
        return std::move(*this);
    }
};

template<typename T>
ReadAwaiter(T&) -> ReadAwaiter<T>;

/*
 * Note: 今天做这个 涉及到模板显式实例化问题 特做记录
 */