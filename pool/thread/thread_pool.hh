#pragma once

#include <thread>
#include "coro/executor/schedule.hh"
#include "event/looper.hh"
#include "thread_context.hh"





class TaskThread {
public:
    TaskThread()= default;

    void start(Acceptor* acceptor=nullptr) {
        thread_ = std::thread([acceptor]() {
            init_running_context(acceptor);
            looper();
        });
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
        destroy_running_context();
        if (thread_.joinable()) {
            thread_.join();
        }
    }

    std::thread thread_;
};
