/************************************************************************
 * 文件名：Executor.hh
 * 
 * 描述：
 *   - None 
 * 接口：
 *   - None
 ************************************************************************/
#pragma once
#include <chrono>
#include <cstddef>
#include <functional>
#include <ratio>
#include <string>

#include "schedule_to_executor.hh"
#include "util/common.hh"
#include "Signal.hh"
#include "util/move_only_function.hh"
#include "coro/executor/schedule.hh"
#include "pool/thread/thread_context.hh"

/// 调度器状态
struct ExecutorStat {
    std::size_t pending_task_count = 0;
    ExecutorStat() = default;
};

struct ScheduleOptions {
    bool prompt = true;
    ScheduleOptions()=default;
};


class Executor {
public:
    using Context = RuntimeContext*;
    static constexpr Context NULLCTX = nullptr;

    using Duration = std::chrono::duration<int64_t, std::micro>;
    using Func = move_only_function<void()>;

    explicit Executor(std::string name = "") : _name(std::move(name)) {}
    virtual ~Executor() = default;

    Executor(const Executor &) = delete;
    Executor &operator=(const Executor &) = delete;

    enum class Priority {
        HIGHEST = 0x0,
        DEFAULT = 0x7,
        YIELD = 0x8,
        LOWEST = 0xF
    };

    /// 如果加入调度失败 返回false ; 如果返回true 迟早会被调度
    virtual bool schedule(Func func, uint64_t schedule_info) {
        return schedule(std::move(func),Duration(0),0);
    };
    /// Func 延迟dur的时间之后执行 ;  slot检测是否
    virtual bool schedule(Func func, Duration dur, uint64_t schedule_info,Slot *slot)=0;

    bool schedule(Func func, Duration dur, uint64_t schedule_info) {
        return schedule(std::move(func),dur,schedule_info,nullptr);
    };


    // Return true if caller runs in the executor.
    virtual bool currentThreadInExecutor() {
        return true;
    };

    virtual ExecutorStat stat() {
        return {};
    };

    /// 返回当前执行器上下文 方便后期指定线程恢复
    virtual Context checkout() {
        return tls_ctx;
    };
    /// 根据上下文 返回指定执行器
    /// WARN: 注意这里checkin执行的时候 handle一定不在scheduler调度队列！！！  一定是执行流到checkin 然后checkin想换线程！
    virtual bool checkin(Func func, Context ctx, ScheduleOptions opts)=0;
    bool checkin(Func func, Context ctx) {
        return checkin(std::move(func),ctx,{});
    };

    const std::string &name() const { return _name; }

private:
    std::string _name;
};
