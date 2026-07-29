/************************************************************************
 * 文件名：thread_context.hh
 * 
 * 描述：
 *   - None 
 * 接口：
 *   - None
 ************************************************************************/
#pragma once
#include <cassert>
#include <thread>

#include "timer/timer_manager.hh"

/// WARN: 当前 每个线程必须在开始的时候 制定使用的acceptor 而且 不能修改
struct Looper;
namespace coro {
    struct scheduler_t;
}
struct Acceptor;

struct RuntimeContext {
    Looper* looper = nullptr;
    coro::scheduler_t* sched = nullptr;
    uint64_t thread_id = 0;
    TimerManager timer_manager;
    explicit RuntimeContext(Acceptor* acceptor = nullptr);

    ~RuntimeContext();

    RuntimeContext(const RuntimeContext&) = delete;
    RuntimeContext& operator=(const RuntimeContext&) = delete;
};



inline thread_local RuntimeContext* tls_ctx = nullptr;

inline void init_running_context(Acceptor* acceptor = nullptr) {
    tls_ctx = new RuntimeContext(acceptor);
}

inline RuntimeContext* get_running_context() {
    assert(tls_ctx!=nullptr);
    return tls_ctx;
}

inline void destroy_running_context() {
    delete tls_ctx;
    tls_ctx = nullptr;
}
