#pragma once
#include "handler.hh"
#include "timer/timer_manager.hh"
#include <sys/timerfd.h>

#include "util/func_stack.hh"


long constexpr MaxTimeoutMs = 500;
inline thread_local bool timer_ready_flag_timeout_statue = false;
class Timer : public Handler {
public:
    // 自动创建 fd
    Timer() : Handler() {
        fd_ = ::timerfd_create(CLOCK_MONOTONIC, TFD_NONBLOCK | TFD_CLOEXEC);
        if (fd_ < 0) {
            throw std::runtime_error("无法分配定时器fd");
        }
        LOG_DEBUG("自动创建fd:{}", fd_);
        type_ = FdType::time_fd;
    }

    // 接管用户提供的 fd
    explicit Timer(int fd) : Handler() {
        if (fd < 0) {
            throw std::runtime_error("非法fd: " + std::to_string(fd));
        }
        set_fd(fd);
        LOG_DEBUG("接管外部fd:{}", fd_);
        type_ = FdType::time_fd;
    }

    ~Timer() {
        if (fd_>=0) {
            ::close(fd_);
            fd_=-1;
        }
    }

    /*
     * - 低延迟/高实时性场景：如在线游戏服务器、高频交易等，要求极快地响应玩家操作或市场变化。建议将超时设置得短一些，通常在 1ms ~ 100ms 之间。
     * - CPU 敏感/低负载场景：如果应用对 CPU 资源非常敏感，且并发量不大，可以适当调大超时时间（如 100ms ~ 1000ms），减少 epoll_wait 被频繁唤醒的系统开销。
     */
    static long next_timeout() {
        auto ms = tls_ctx->timer_manager.next_timeout();
        if (ms.has_value() && ms.value().count() <= MaxTimeoutMs) {
            timer_ready_flag_timeout_statue = false;
            return ms.value().count();
        }else {
            timer_ready_flag_timeout_statue = true;
            return MaxTimeoutMs;
        }

        return MaxTimeoutMs;
    }

    static void execute_expire_events() {
        auto tasks = tls_ctx->timer_manager.process_expired();
        for (const auto& task : tasks) {
            task.callback();
        }
    }

    bool set_timeout(uint64_t ms, bool is_periodic = false) {
        // timerfd 的 0 表示取消；这里的 0 表示立即/不足 1ms 到期
        if (ms == 0) {
            ms = 1;
        }

        struct itimerspec new_value{};
        new_value.it_value.tv_sec = ms / 1000;
        new_value.it_value.tv_nsec = (ms % 1000) * 1000000;
        if (is_periodic) {
            new_value.it_interval = new_value.it_value;
        }
        return ::timerfd_settime(fd_, 0, &new_value, nullptr) == 0;
    }

    void handle_timer_event() {
        uint64_t expirations;
        // 必须读取，否则 epoll 会一直触发可读事件
        ssize_t n = ::read(fd_, &expirations, sizeof(expirations));
        if (n != sizeof(expirations)) {
            // 处理读取失败或非阻塞下没有数据的情况 (EAGAIN)
            return;
        }
        // 读取成功后，执行过期的定时任务
        execute_expire_events();
    }

};