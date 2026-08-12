/************************************************************************
* 文件名：micro.hh
 *
 * 描述：
 *   - None
 * 接口：
 *   - None
 ************************************************************************/
#pragma once

// 1. 分支预测优化 (C++20 标准属性)
#define AS_LIKELY   [[likely]]
#define AS_UNLIKELY [[unlikely]]

// 2. 强制内联 (Clang/GCC 扩展)
#define AS_INLINE __attribute__((__always_inline__)) inline

// 3. 动态库符号导出 (Linux/Clang 标准做法)
#define AS_EXPORT __attribute__((__visibility__("default")))

// 4. AddressSanitizer 检测 (Clang 内置特性宏)
#if __has_feature(address_sanitizer)
#define AS_INTERNAL_USE_ASAN 1
#else
#define AS_INTERNAL_USE_ASAN 0
#endif

// 5. 协程生命周期与性能优化 (Clang 专属扩展)
// 提示协程句柄仅在协程完成时才能被安全销毁
#if __has_cpp_attribute(clang::coro_only_destroy_when_complete)
#define CORO_ONLY_DESTROY_WHEN_DONE [[clang::coro_only_destroy_when_complete]]
#else
#define CORO_ONLY_DESTROY_WHEN_DONE
#endif

// 提示 co_await 之后的某些状态保存可以被编译器省略
#if __has_cpp_attribute(clang::coro_await_elidable)
#define ELIDEABLE_AFTER_AWAIT [[clang::coro_await_elidable]]
#else
#define ELIDEABLE_AFTER_AWAIT
#endif