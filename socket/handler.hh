/************************************************************************
 * 文件名：handler.hh
 * 
 * 描述：
 *   - None 
 * 接口：
 *   - 这个是对fd的封装
 ************************************************************************/
#pragma once
#include <sys/epoll.h>


class Handler{

public:
    enum class FdType {
        accept_fd, // acceptor
        client_fd, // connection
        event_fd,  // notify
        time_fd    // time
    };
    Handler(int fd, FdType type)
       : fd_(fd),
         type_(type) {
    }


    Handler()=default;

    // **************************Epoller事件的封装*******************************
    void add_event(uint32_t events) noexcept {
        events_ |= events;
    }
    void del_event(uint32_t events) noexcept {
        events_ &= ~events;
    }
    void mod_event(uint32_t events) noexcept {
        events_ = events;
    }
    [[nodiscard]]bool has_event(uint32_t event) const noexcept {
        return (events_ & event) != 0;
    }
    [[nodiscard]]uint32_t events() const noexcept {
        return events_;
    }

    // **************************fcntl:文件描述符 (File Descriptor) 本身的属性的封装*******************************

    bool set_nonblock(bool enable = true) const;    /// 设置非阻塞
    bool get_nonblock() const;

    bool set_cloexec(bool enable = true) const; /// 设置 close-on-exec
    bool get_cloexec() const;


    bool shutdown_read() const; /// 关闭读

    bool shutdown_write() const;    /// 关闭写

    bool shutdown_rdwr() const; /// 关闭读写

    // **************************setsockopt:协议栈 (Protocol Stack) 层面的属性的封装*******************************

    bool set_reuseaddr(bool enable = true) const; /// 设置 SO_REUSEADDR time_wait的时候 也能使用;地址复用
    bool get_reuseaddr() const;


    bool set_keepalive(bool enable = true) const;/// 设置 SO_KEEPALIVE 内核级别保活
    bool get_keepalive() const;


    bool set_nodelay(bool enable = true) const;/// 设置 TCP_NODELAY
    bool get_nodelay() const;


    bool set_linger(bool enable, int linger_sec = 0) const;/// 设置 SO_LINGER，优雅/强制关闭
    bool get_linger(bool& enable, int& linger_sec) const;



public:
    int fd() const;

    void set_fd(int fd);

    FdType type() const;

    void set_type(FdType type);
protected:
    uint32_t events_{0};	// epoll监听的事件
    int fd_;
    FdType type_;
};
