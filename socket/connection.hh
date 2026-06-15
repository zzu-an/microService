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
#include <cstdint>
#include <string>
#include <utility>
#include <sys/epoll.h>


/*
 * 1. epoll执行之后 直接绑定connection的ptr
 * 2. handle(conn) 协程不直接销毁
 * 3. 直接连接
 *
 */


#include "handler.hh"
#include "handler.hh"
#include "../test/thread_impl.hh"
#include "coro/future/future.hh"
#include "event/epoll.hh"

using namespace coro;

class Epoller;

// 协议会话层
class ConnSession {

};



/// 对socket文件描述符的封装
/// 网络层 这里要对连接进行复用 不能直接回收
class Connection : public Handler {
public:
    enum State { Disconnected, Connecting, Connected, Disconnecting };
    struct SocketCfg {
        int port_;
        std::string ip_;
    };

    Connection(int fd,std::string ip,uint16_t port) : Handler() {
        fd_ = fd;
        cfg_.ip_ = std::move(ip);
        cfg_.port_ = port;
        type_ = FdType::client_fd;
    }


    struct ReadAwaiter {
        static bool await_ready() noexcept {
            return false;
        }
        bool await_suspend(std::coroutine_handle<> h) {
            handle = h;
            return true;
        }
        void await_resume() {}
        std::coroutine_handle<> handle;
    };

    struct WriteAwaiter {
        static bool await_ready() noexcept {
            return false;
        }
        bool await_suspend(std::coroutine_handle<> h) {
            handle = h;
            return true;
        }
        void await_resume() {

        }

        std::coroutine_handle<> handle;
    };

    ReadAwaiter read() {
        return ReadAwaiter{};
    }

    WriteAwaiter write() {
        return WriteAwaiter{};
    }

    void set_client_attr() {
        set_nonblock(fd_);
    }

public:
    uint32_t events_;	// epoll监听的事件
    uint32_t eventsRes_;// epoll_wait 返回的就绪事件
    State state_;		// 文件描述符的状态
    ConnSession* content_;		// 上下文
    SocketCfg cfg_;		// channel的配置
};



