/************************************************************************
 * 文件名：connection.hh
 * 
 * 描述：
 *   - None 
 * 接口：
 *   - 这个是对listen_client_fd的封装
 ************************************************************************/
#pragma once
#pragma once
#include <coroutine>
#include <string>
#include <utility>


/*
 * 1. epoll执行之后 直接绑定connection的ptr
 * 2. handle(conn) 协程不直接销毁
 * 3. 直接连接
 *
 */


#include "handler.hh"
#include "analysis/Buffer.hh"
#include "analysis/transmit/transport.hh"
#include "coro/future/connection.hh"
#include "coro/future/Lazy.hh"
#include "analysis/session/session.hh"

using namespace coro;

class Epoller;

size_t constexpr SingleMessageSize = 1024;

/// 对socket文件描述符的封装
/// 网络层 这里要对连接进行复用 不能直接回收
class Connection : public Handler {
public:
    enum State { Disconnected, Connecting, Connected, Disconnecting ,Error}; // Error之后要清理状态 然后转为Disconnected

    struct SocketCfg {
        int port_;
        std::string ip_;
    };

    Connection(int fd,std::string ip,uint16_t port) : Handler(fd,FdType::client_fd) {
        cfg_.ip_ = std::move(ip);
        cfg_.port_ = port;
    }

    void set_client_attr() {
        set_nonblock(fd_);
    }
    void set_transport(std::unique_ptr<Transport> t) {
        transport_ = std::move(t);
    }
    void set_session(std::unique_ptr<Session> s) {
        session_ = std::move(s);
    }

    bool setReadHandle(std::coroutine_handle<> h) {
        if (readAwaiter_) AS_UNLIKELY{
            return false;
        }else {
            readAwaiter_ = h;
            return true;
        }
    }
    bool setWriteHandle(std::coroutine_handle<> h) {
        if (writeAwaiter_) AS_UNLIKELY{
            return false;
        }else {
            writeAwaiter_ = h;
            return true;
        }
    }

    void enabled_read_event(std::coroutine_handle<> h) ;

    void notify_readable() {
        const auto h = std::exchange(readAwaiter_,{});
        tls_ctx->sched->spawn(h);
    }

    void notify_writable() {
        const auto h = std::exchange(writeAwaiter_,{});
        tls_ctx->sched->spawn(h);
    }

    void notify_error() {
        wake_all_waiters();
        state_ = Error;
    }
    void wake_all_waiters() {
        auto read_h =std::exchange(readAwaiter_,{});
        auto write_h = std::exchange(writeAwaiter_,{});
        if (read_h) tls_ctx->sched->spawn(read_h);
        if (write_h) tls_ctx->sched->spawn(write_h);
    }


    struct WriteAwaiter {

    };

    Lazy<size_t> read(std::span<std::byte> buf) {
        assert(!transport_);
        assert(!session_);
        while (true) {
            if (state_==Error) co_return 0;

            auto r = transport_->TryRead(buf);
            switch (r.status) {
                case IoStatus::Ok:
                    co_return r.bytes;
                case IoStatus::WantRead:
                    co_await ReadAwaiter(*this);
                    break;
                case IoStatus::WantWrite:
                    logicAssert(false,"not impl");
                    break;
                case IoStatus::Closed:
                    co_return 0;
                case IoStatus::Error:
                    throw std::runtime_error("io读取出错!");
            }
        }
    }

public:
    uint32_t events_;	// epoll监听的事件
    uint32_t eventsRes_;// epoll_wait 返回的就绪事件
    State state_;		// 文件描述符的状态
    SocketCfg cfg_;		// channel的配置

    std::coroutine_handle<> readAwaiter_;
    std::coroutine_handle<> writeAwaiter_;
    Buffer input_;
    Buffer output_;
    std::unique_ptr<Transport> transport_;
    std::unique_ptr<Session> session_;
};



