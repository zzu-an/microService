#pragma once

#include "thread_define.hh"
#include "coro/future/Executor.hh"

// 中心拥有对象 线程使用对象 这样线程死了 对象声明周期还在
struct Worker : Executor{
    static Context CreateWorker(){
        const auto t = new TaskThread();
        t->start();
        _threads.push_back(t);
        return t->get_context();
    }

    bool schedule(Func func, Duration dur, uint64_t schedule_info,Slot *slot) override {
        auto idx = count.fetch_add(1) % _threads.size();
        TaskThread* t = _threads[idx];
        auto* ctx =  t->get_context();
        /// TODO: 延迟时间实现
        /// TODO: Slot提前结束等待 开始执行
        return _sche_(std::move(func),ctx);
    };

    static bool _sche_(Func func,Context ctx) {
        // LOG_DEBUG("sche,{},{},{}",get_os_thread_id(),tls_ctx->thread_id,ctx->thread_id);
        auto detached = DetachedTask::make_detached(std::move(func));
        /// TODO: 延迟时间实现
        /// TODO: Slot提前结束等待 开始执行
        if (ctx==NULLCTX || ctx->thread_id==tls_ctx->thread_id) {
            tls_ctx->sched->spawn(
                detached.release()
            );
        }else {
            // LOG_DEBUG("asche,{},{},{}",get_os_thread_id(),tls_ctx->thread_id,ctx->thread_id);
            ctx->sched->spawn(detached.release(),tls_ctx->thread_id);
        }
        return true;
    }

    bool checkin(Func func, Context ctx, ScheduleOptions opts) override {
        return _sche_(std::move(func),ctx);
    }


    std::atomic<uint64_t> count;
    inline static std::vector<TaskThread*> _threads;
};




static auto global_workers = Worker();

// 主线程 accept 后调用：把新连接交给「当前 active_conns_ 最小」的 worker，
// 在该 worker 的线程上建 Connection、注册 fd、启动 session。
inline void dispatch_connection(int fd, std::string ip, uint16_t port) {
    auto& threads = Worker::_threads;
    if (threads.empty()) {
        ::close(fd);
        return;
    }

    TaskThread* best = threads[0];
    std::size_t best_n =
        best->get_context()->looper->active_conns_.load(std::memory_order_relaxed);
    for (std::size_t i = 1; i < threads.size(); ++i) {
        auto* looper = threads[i]->get_context()->looper;
        auto n = looper->active_conns_.load(std::memory_order_relaxed);
        if (n < best_n) {
            best_n = n;
            best = threads[i];
        }
    }

    auto* ctx = best->get_context();
    ctx->looper->active_conns_.fetch_add(1, std::memory_order_relaxed);

    Worker::_sche_(
        [ctx, fd, ip, port]() {
            ctx->looper->setup_connection(fd, ip, port);
        },
        ctx
    );

    ctx->looper->wake();
}