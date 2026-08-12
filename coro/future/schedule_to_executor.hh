/************************************************************************
 * 文件名：schedule_to_executor.hh
 * 
 * 描述：
 *   - None 
 * 接口：
 *   - None
 ************************************************************************/
#pragma once
#include "coro/executor/schedule.hh"

#include "util/move_only_function.hh"
class DetachedTask {
public:
    struct promise_type {
        DetachedTask get_return_object() noexcept {
            return DetachedTask{
                handle_t::from_promise(*this)
            };
        }

        std::suspend_always initial_suspend() noexcept {
            return {};
        }

        std::suspend_never final_suspend() noexcept {
            return {};
        }

        void return_void() noexcept {}

        void unhandled_exception() noexcept {
            std::terminate();
        }
    };

    std::coroutine_handle<> release() noexcept {
        return std::exchange(handle_, {});
    }

    /*
     NOTE: !!!!!!!
    struct Args {};

    void A(Args) {}
    void A(Args&&) {}

    int main() {
        Args x;
        A(std::move(x));   // error: ambiguous  因为对 std::move(x) 这个右值来说，两者都是同等级的可行匹配：
        A(Args arg);    // 可以：用右值构造按值参数
        A(Args&& arg);  // 可以：右值直接绑定到右值引用
    }

    但是语义不同 在协程里尤为明显 我的段错误就是这个原因导致的
    Args&& 储存的其实还是引用 导致在协程捕获的时候 携带的是函数参数需要的 指针
    Args   会先进行一次构造 然后调用构造函数！！！
     */
    static DetachedTask make_detached(move_only_function<void()> func) {
        func();
        co_return;
    }

private:
    using handle_t =
        std::coroutine_handle<promise_type>;

    explicit DetachedTask(handle_t h)
        : handle_(h) {}

    handle_t handle_;
};
