/************************************************************************
 * 文件名：trait.hh
 * 
 * 描述：
 *   - None 
 * 接口：
 *   - None
 ************************************************************************/
#pragma once

#include <utility>

/*
 * 这里的右值转发可以携带值的类型 防止 转换过程中丢失值的类型 绑定错 coAwait 方法 或者啥的
 * 函数方法 可以针对传入值的类型 决定是调用 左值函数 还是 右值函数
 */


template <class T>
concept HasCoAwaitMethod = requires(T&& awaitable) {
    std::forward<T>(awaitable).coAwait(nullptr);
};

/// 看类内部是否实现了 co_await函数
template <class T>
concept HasMemberCoAwaitOperator = requires(T&& awaitable) {
    std::forward<T>(awaitable).operator co_await();
};

/// 看有没有全局函数 可以接受这个类型
template <class T>
concept HasGlobalCoAwaitOperator = requires(T&& awaitable) {
    operator co_await(std::forward<T>(awaitable));
};


template <typename Awaitable>
auto getAwaitable(Awaitable&& awaitable) {
    return std::forward<Awaitable>(awaitable);
}

/// 1. 有 co_await转换 先转换
/// 2. 是左值 不转换 因为有生命周期
/// 3. 临时对象 防止死掉 转换一下
template <typename Awaitable>
decltype(auto) getAwaiter(Awaitable&& awaitable) {
    if constexpr (HasMemberCoAwaitOperator<Awaitable>)
        return std::forward<Awaitable>(awaitable).operator co_await();
    else if constexpr (HasGlobalCoAwaitOperator<Awaitable>)
        return operator co_await(std::forward<Awaitable>(awaitable));
    else if constexpr (std::is_lvalue_reference_v<Awaitable>)
        return awaitable;
    else
        return getAwaitable(std::forward<Awaitable>(awaitable));
}