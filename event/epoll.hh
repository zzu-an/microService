/************************************************************************
 * 文件名：epoll.h
 * 描述：
 *
 * 接口：
 *   - None
 ************************************************************************/
#pragma once

#include <stdexcept>
#include <unistd.h>
#include <vector>
#include <sys/epoll.h>


class Epoller {
public:
    explicit Epoller(int max_events = 1024)
        : epoll_fd_(::epoll_create1(0)), max_events_(max_events), events_(max_events) {
        // epoll_create1(0) 推荐用法，返回 epoll fd
        // 特殊处理: 失败时抛异常
        if (epoll_fd_ < 0) throw std::runtime_error("epoll_create1 failed");
    }
    ~Epoller() {
        if (epoll_fd_ >= 0) ::close(epoll_fd_);
    }
    // 添加 fd 到 epoll
    bool add(int fd, uint32_t events, void* ptr = nullptr) const {
        struct epoll_event ev{.events = events, .data = {.ptr = ptr}};
        return ::epoll_ctl(epoll_fd_, EPOLL_CTL_ADD, fd, &ev) == 0;
    }
    // 修改 fd 监听事件
    bool mod(int fd, uint32_t events, void* ptr = nullptr) {
        struct epoll_event ev{.events = events, .data = {.ptr = ptr}};
        return ::epoll_ctl(epoll_fd_, EPOLL_CTL_MOD, fd, &ev) == 0;
    }
    // 删除 fd
    bool del(int fd) {
        // 特殊处理: epoll_ctl 的 event 参数可为 nullptr
        return ::epoll_ctl(epoll_fd_, EPOLL_CTL_DEL, fd, nullptr) == 0;
    }
    // 单次等待事件，不循环
    int run(int timeout_ms = -1) {
        // timeout_ms: 等待时间，-1 表示无限等待
        // 返回就绪事件数
        return ::epoll_wait(epoll_fd_, events_.data(), max_events_, timeout_ms);
    }
    // 获取上次 run 的事件
    struct epoll_event& get_event(int idx) { return events_[idx]; }
    int epoll_fd() const { return epoll_fd_; }
    int max_events() const { return max_events_; }
private:
    int epoll_fd_;
    int max_events_;
    std::vector<epoll_event> events_;
};





