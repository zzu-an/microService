/************************************************************************
 * 文件名：looper.hh
 * 
 * 描述：
 *   - None 
 * 接口：
 *   - None
 ************************************************************************/
#pragma once

#include <netinet/in.h>

#include "epoll.hh"
#include "analysis/session/http1_session.hh"
#include "analysis/transmit/tcp_transport.hh"
#include "socket/acceptor.hh"
#include "log/log_interface.hh"
#include "socket/connection.hh"
#include "socket/timer.hh"
// auto server_ = Acceptor("127.0.0.1",port);
// if (!server_.listen()) throw std::runtime_error("端口监听失败");


/// NOTE: Timer timer;会自动初始化一次 然后 自己调用timer = Timer();移动构造一次
class Looper {
public:
    Looper(Acceptor* server):server_(server){}
    Looper():server_(nullptr){}
    void init() {
        LOG_DEBUG("初始化Looper");
        poller_ = Epoller(1024);
        if (server_) {
            if (!server_->listen_status()) throw std::runtime_error("服务器没开启监听");
            server_->mod_event(EPOLLIN);
            poller_.add(server_->fd(),server_->events(),server_);
        }

        timer = new Timer();
        timer->mod_event(EPOLLIN | EPOLLET);
        poller_.add(timer->fd(),timer->events(),timer);
    }

    template<typename Conn>
    void remove_conn(Conn conn) {
        if constexpr (std::is_base_of_v<Connection,Conn>) {
            ::close(conn.fd());
            conn_pool_.destroy(&conn);
        } else {
            static_assert("目前只支持Connection");
        }
    }

    void event_loop() {
        timer->set_timeout(Timer::next_timeout());
        int events_count = poller_.run();
        for (int i=0;i<events_count;i++) {
            auto event = poller_.get_event(i);
            auto type = static_cast<Handler*>(event.data.ptr)->type();
            if (type==Handler::FdType::accept_fd) {
                LOG_DEBUG("[New Connection] on listen_fd");
                while (true) {
                    std::string cli_addr{};
                    uint16_t port{};
                    auto cli_fd = server_->accept(&cli_addr,&port);
                    if (cli_fd==-1) {
                        if (errno == EAGAIN || errno == EWOULDBLOCK) {
                            LOG_DEBUG("连接被全部消费");
                            break;
                        }
                        LOG_WARN("出现异常");
                        break;
                    }
                    auto* conn = conn_pool_.create<Connection>(cli_fd,cli_addr,port);
                    conn->set_client_attr();
                    conn->set_session(std::make_unique<Http1Session>(Http1Session()));
                    conn->set_transport(std::make_unique<TcpTransport>(TcpTransport(conn->fd())));
                    conn->mod_event(EPOLLIN | EPOLLET);
                    auto st = poller_.add(conn->fd(),conn->events(),conn);
                    if (!st) {
                        close(cli_fd);
                        conn_pool_.destroy(conn);
                    }else {
                        LOG_INFO("{} 被进入连接",cli_addr);
                        conn->session_->run(*conn).start([](auto&&){});
                    }
                }
            }else if (type == Handler::FdType::client_fd){
                auto* conn = static_cast<Connection*>(event.data.ptr);
                LOG_DEBUG("Connection[{}] receive message",conn->fd());

                uint32_t events = event.events;
                if (events & EPOLLIN) {
                    conn->handleReadEvent();
                }else if (events & EPOLLOUT) {
                    conn->notify_writable();
                }else if (events & (EPOLLERR | EPOLLHUP | EPOLLRDHUP)) {
                    conn->notify_error();
                }else {
                    logicAssert(false,"not impl");
                }
            }else if (type == Handler::FdType::time_fd) {
                if (!timer_ready_flag_timeout_statue) {
                    LOG_TRACE("event from time_fd");
                }

                timer->handle_timer_event();
            }else {

            }
        }
    }

    bool add_event(const int fd, const uint32_t events, void *ptr = nullptr) const {
        return poller_.add(fd,events,ptr);
    }
    bool mod_event(const int fd, const uint32_t events, void *ptr = nullptr) {
        return poller_.mod(fd,events,ptr);
    }


private:
    Acceptor* server_;
    Epoller poller_;
    Timer* timer{nullptr};
    int port_ = 12000;
    mem::ObjectPool conn_pool_{sizeof(Connection)};
};