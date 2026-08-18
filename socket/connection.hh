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
#include "analysis/TBuffer.hh"
#include "analysis/transmit/transport.hh"
#include "coro/future/Lazy.hh"
#include "analysis/session/session.hh"
#include "pool/memory/memory_pool.hh"


using namespace coro;

class Epoller;

size_t constexpr SingleMessageSize = 1024;




/// 对socket文件描述符的封装
/// 网络层 这里要对连接进行复用 不能直接回收
class Connection : public Handler {
public:
    enum class ConnState { Connecting, Connected, Closing ,Closed}; // Error之后要清理状态 然后转为Disconnected
    struct ReadState {
        enum class State {Open,Eof,Error};
        std::coroutine_handle<> handle{};
        bool active{false};
        State state{State::Open};
    };
    struct WriteState {
        enum class State {Open,Eof,Error};
        std::coroutine_handle<> handle{};
        bool active{false};
        State state{State::Open};
    };

    /// 直接读入目标：非空时 handleReadEvent 把 recv 的结果写到这里（body 零拷贝直读）
    struct ReadTarget {
        std::byte* data{nullptr};
        size_t capacity{0};   // 剩余可写字节
    };


    struct SocketCfg {
        int port_;
        std::string ip_;
    };

    Connection(int fd,std::string ip,uint16_t port) : Handler(fd,FdType::client_fd){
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

    // void enabled_read_event(std::coroutine_handle<> h) ;

    void notify_readable() {
        auto& waiter = read_state_;
        if (!waiter.active) {
            return;
        }

        waiter.active = false;

        auto h = std::exchange(
            waiter.handle,
            std::coroutine_handle<>{}
        );
        if (h) {
            tls_ctx->sched->spawn(h);
        }
    }

    void notify_writable() {
        auto& waiter = write_state_;
        if (!waiter.active) {
            return;
        }

        waiter.active = false;

        auto h = std::exchange(
            waiter.handle,
            std::coroutine_handle<>{}
        );
        if (h) {
            tls_ctx->sched->spawn(h);
        }
    }

    void notify_error() {
        write_state_.state = WriteState::State::Error;
        read_state_.state = ReadState::State::Error;
        notify_writable();
        notify_readable();
    }

    void handleReadEvent() {
        bool gotData = false;

        while (true) {
            std::span<std::byte> buf;
            if (direct_read_) {
                // body 零拷贝直读：recv 直接写进 chunk
                if (body_target_.capacity == 0) {
                    // 当前 chunk 已读满，交给 session 换下一个目标
                    goto finished;
                }
                buf = {body_target_.data, body_target_.capacity};
            } else {
                input_.ensureWritable(SingleMessageSize);
                auto range = input_.writableSpan();
                buf = {input_.data(range.offset), range.length};
            }

            auto r = transport_->TryRead(buf);
            switch (r.status) {
                case IoStatus::Ok: {
                    logicAssert(
                        r.bytes <= buf.size(),
                        "TryRead returned invalid byte count"
                    );
                    if (r.bytes == 0) {
                        read_state_.state = ReadState::State::Eof;
                        goto finished;
                    }
                    if (direct_read_) {
                        body_target_.data += r.bytes;
                        body_target_.capacity -= r.bytes;
                    } else {
                        input_.commit(r.bytes);// 提交信息
                    }
                    gotData = true;
                    continue;
                }
                case IoStatus::Closed: {
                    read_state_.state = ReadState::State::Eof;
                    goto finished;
                }
                case IoStatus::WantRead:
                    // epoll 通知 EAGAIN 此时不能恢复协程
                    goto finished;
                case IoStatus::WantWrite:
                    logicAssert(false,"read operation WantWrite not implemented");
                    goto finished;
                case IoStatus::Error: {
                    read_state_.state = ReadState::State::Error;
                    goto finished;
                }
            }
        }
    finished:
        if (gotData || read_state_.state == ReadState::State::Eof || read_state_.state == ReadState::State::Error) {
            // 1. 真正读到了新数据
            // 2. EOF
            // 3. Error
            notify_readable();
        }
    }

    bool flushOutput() {
        while (output_.readableBytes() > 0) {
            auto range = output_.readableRange();

            std::span<const std::byte> buf{
                output_.data(range.offset),
                range.length
            };

            auto r = transport_->TryWrite(buf);

            switch (r.status) {
                case IoStatus::Ok:
                    logicAssert(
                        r.bytes > 0 && r.bytes <= buf.size(),
                        "invalid TryWrite byte count"
                    );

                    output_.consume(r.bytes);
                    continue;

                case IoStatus::WantWrite:
                    return false;

                case IoStatus::Closed:
                    write_state_.state =
                        WriteState::State::Eof;

                    return false;

                case IoStatus::Error:
                    write_state_.state =
                        WriteState::State::Error;

                    return false;

                case IoStatus::WantRead:
                    logicAssert(
                        false,
                        "TryWrite returned WantRead"
                    );
            }
        }

        return true;
    }

    void handleWriteEvent();


    struct WriteAwaiter {

    };

public:

    uint32_t eventsRes_;// epoll_wait 返回的就绪事件
    ConnState conn_state_;		// 文件描述符的状态
    ReadState read_state_;
    WriteState write_state_;

    SocketCfg cfg_;		// channel的配置

    std::coroutine_handle<> readAwaiter_;
    std::coroutine_handle<> writeAwaiter_;
    TBuffer input_;
    TBuffer output_;

    // body 零拷贝直读阶段：recv 目标，由 session 设置/清理
    ReadTarget body_target_;
    bool       direct_read_{false};

    // mem::MemoryPool pool_;
    // PendingState pending_read_;
    std::unique_ptr<Transport> transport_;
    std::unique_ptr<Session> session_;
};

