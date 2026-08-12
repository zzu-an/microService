/************************************************************************
 * 文件名：thread_define.hh
 * 
 * 描述：
 *   - None 
 * 接口：
 *   - None
 ************************************************************************/
#pragma once


#include <latch>
#include <thread>
#include "coro/executor/schedule.hh"
#include "event/looper.hh"
#include "thread_context.hh"





class TaskThread {
public:
    TaskThread()= default;

    void start(Acceptor* acceptor=nullptr) {
        thread_ = std::thread([this,acceptor]() {
            /// TODO 只同步一次！！！！！
            init_running_context(acceptor);
            ctx.store(tls_ctx,std::memory_order_release);
            ready_.count_down();
            looper();
        });
        ready_.wait();
    }

    [[nodiscard]] RuntimeContext* get_context() const {
        return ctx.load(std::memory_order_acquire);
    }

    void stop(){}

    static void looper() {
        while (true) {
            tls_ctx->sched->run();
            tls_ctx->looper->event_loop();  // 单次运行 这里可能会阻塞 因为epoll_wait
        }
    }

    ~TaskThread() {
        stop();
        // WARN: 这里释放有问题！！！
        // destroy_running_context();
        if (thread_.joinable()) {
            thread_.join();
        }
    }
    std::latch ready_{1};
    std::thread thread_;
    std::atomic<RuntimeContext*> ctx{nullptr};
};

