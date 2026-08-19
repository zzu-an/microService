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

// 主线程 accept 后调用：轮询把新连接交给 worker，
// 在该 worker 的线程上建 Connection、注册 fd、启动 session。
inline void dispatch_connection(int fd) {
    auto& threads = Worker::_threads;
    if (threads.empty()) {
        ::close(fd);
        return;
    }

    static std::size_t next_worker = 0;
    TaskThread* best = threads[next_worker];
    next_worker = (next_worker + 1) % threads.size();

    auto* ctx = best->get_context();
    ctx->looper->enqueue_connection(fd);
}
