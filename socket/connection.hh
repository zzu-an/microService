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
    enum class ConnState { Connecting, Connected, Closing ,Closed}; // Error之后要清理状态 然后转为Disconnected
    enum class ReadState {Open,Eof,Error};
    enum class WriteState {Open,Shutdown,Error};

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

        if (readAwaiter_ ) AS_UNLIKELY{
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
        logicAssert(static_cast<bool>(readAwaiter_),"这里被恢复的读句柄不能为空啊");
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

    struct PendingState {
        std::coroutine_handle<> handle;
        std::span<std::byte> buf{};
        Try<size_t> result;
        bool active; // 是否有协程等待
    };



    void handleReadEvent() {
        auto& op = pending_read_;
        if (!op.active) {
            // 当前没有等待协程
            return;
        }
        auto r = transport_->TryRead(op.buf);
        switch (r.status) {
            case IoStatus::Ok: {
                op.result.emplace(r.bytes);
                op.active = false;
                auto h = std::exchange(op.handle,std::coroutine_handle<>{});
                if (h)h.resume();
                return;
            }
            case IoStatus::Closed: {
                op.result.emplace(0);
                op.active = false;
                auto h = std::exchange(op.handle,std::coroutine_handle<>{});
                if (h)h.resume();
                return;
            }
            case IoStatus::WantRead:
                // epoll 通知 EAGAIN 此时不能恢复协程
                return;
            case IoStatus::WantWrite:
                logicAssert(false,"read operation WantWrite not implemented");
                return;
            case IoStatus::Error: {
                op.result.setException(std::make_exception_ptr(std::runtime_error("io出错")));
                op.active = false;
                auto h = std::exchange(op.handle,std::coroutine_handle<>{});
                if (h)h.resume();
                return;
            }
        }
    }

    struct WriteAwaiter {

    };

public:
    uint32_t events_;	// epoll监听的事件
    uint32_t eventsRes_;// epoll_wait 返回的就绪事件
    ConnState conn_state_;		// 文件描述符的状态
    ReadState read_state_;

    SocketCfg cfg_;		// channel的配置

    std::coroutine_handle<> readAwaiter_;
    std::coroutine_handle<> writeAwaiter_;
    Buffer input_;
    Buffer output_;
    PendingState pending_read_;
    std::unique_ptr<Transport> transport_;
    std::unique_ptr<Session> session_;
};



struct ConnectionReadAwaiter {
    ConnectionReadAwaiter(Connection& conn,std::span<std::byte> buf):conn_(conn),buf_(buf){}

    auto coAwait(Executor*) {
        return std::move(*this);
    }

    bool await_ready() {
        auto r = conn_.transport_->TryRead(buf_);
        LOG_DEBUG("当前的状态是: {},{} ",static_cast<int>(r.status),r.bytes);

        switch (r.status) {
            case IoStatus::Ok:
                conn_.pending_read_.result.emplace(r.bytes);
                return true;

            case IoStatus::Closed:
                conn_.pending_read_.result.emplace(0);
                return true;

            case IoStatus::WantRead:
                // 当前没数据，需要进入 epoll
                return false;

            case IoStatus::WantWrite:
                logicAssert(false, "read WantWrite not implemented");
                return false;

            case IoStatus::Error:
                throw std::runtime_error("io读取出错!");
        }
    }

    void await_suspend(std::coroutine_handle<> h) {
        auto& op = conn_.pending_read_;
        // BUG: 怎么检测 是否有多个协程等待同一个conn
        logicAssert(!op.active,"多个协程等待同一个conn 目前不允许");
        op.handle = h;
        op.buf = buf_;
        op.result.emplace(0);
        op.active = true;
        conn_.enabled_read_event(h);
    }

    size_t await_resume() {
        auto& op = conn_.pending_read_;
        if (op.result.hasError()) {
            std::rethrow_exception(op.result.getException());
        }
        return op.result.value();
    }
private:
    Connection& conn_;
    std::span<std::byte> buf_;
};