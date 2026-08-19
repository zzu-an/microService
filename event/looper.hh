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
#include <sys/eventfd.h>
#include <atomic>
#include <cstddef>
#include <cstdint>
#include <string>

#include "epoll.hh"
#include "analysis/session/http1_session.hh"
#include "analysis/transmit/tcp_transport.hh"
#include "socket/acceptor.hh"
#include "log/log_interface.hh"
#include "socket/connection.hh"
#include "socket/timer.hh"
#include "util/lock_free_queue.hh"

// 由 pool/thread/thread_pool.hh 定义：把新连接 fd 交给「最少连接」的 worker。
// 放这里声明、在 thread_pool.hh 里实现，是为了避免 looper.hh 反向依赖 thread_pool.hh（循环包含）。
void dispatch_connection(int fd);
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

        // 跨线程投递任务后用它唤醒本线程的 epoll_wait（主线程不投递给它，但统一创建无妨）
        wakeup_fd_ = ::eventfd(0, EFD_NONBLOCK | EFD_CLOEXEC);
        if (wakeup_fd_ < 0) throw std::runtime_error("eventfd 创建失败");
        wakeup_handler_.set_fd(wakeup_fd_);
        wakeup_handler_.set_type(Handler::FdType::event_fd);
        wakeup_handler_.mod_event(EPOLLIN | EPOLLET);
        poller_.add(wakeup_fd_, wakeup_handler_.events(), &wakeup_handler_);
    }

    // 唤醒本线程阻塞中的 epoll_wait（由其他线程投递任务后调用）
    void wake() {
        if (wakeup_pending_.exchange(true, std::memory_order_acq_rel)) {
            return;
        }
        uint64_t one = 1;
        ssize_t n;
        do {
            n = ::write(wakeup_fd_, &one, sizeof(one));
        } while (n < 0 && errno == EINTR);
        if (n < 0) {
            wakeup_pending_.store(false, std::memory_order_release);
        }
    }

    void enqueue_connection(int fd) {
        active_conns_.fetch_add(1, std::memory_order_relaxed);
        pending_connections_.push(fd);
        wake();
    }

    // 在「拥有该连接的 worker 线程」上执行：建 Connection + 注册 fd + 启动 session。
    void setup_connection(int fd) {
        auto* conn = conn_pool_.create<Connection>(fd);
        conn->set_session(std::make_unique<Http1Session>(Http1Session()));
        conn->set_transport(std::make_unique<TcpTransport>(TcpTransport(conn->fd())));
        conn->mod_event(EPOLLIN | EPOLLET);
        auto st = poller_.add(conn->fd(), conn->events(), conn);
        if (!st) {
            ::close(fd);
            conn_pool_.destroy(conn);
            active_conns_.fetch_sub(1, std::memory_order_relaxed);
        } else {
            conn->session_->run(*conn).start([](auto&&) {});
        }
    }

    void remove_conn(Connection& conn) {
        ::close(conn.fd());
        conn_pool_.destroy(&conn);
        active_conns_.fetch_sub(1, std::memory_order_relaxed);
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
                    auto cli_fd = server_->accept();
                    if (cli_fd==-1) {
                        if (errno == EAGAIN || errno == EWOULDBLOCK) {
                            LOG_DEBUG("连接被全部消费");
                            break;
                        }
                        LOG_WARN("出现异常");
                        break;
                    }
                    dispatch_connection(cli_fd);
                }
            }else if (type == Handler::FdType::event_fd) {
                uint64_t v;
                while (::read(wakeup_fd_, &v, sizeof(v)) > 0) {}
                wakeup_pending_.store(false, std::memory_order_release);
                pending_connections_.drain_all([this](int fd) {
                    setup_connection(fd);
                });
            }else if (type == Handler::FdType::client_fd){
                auto* conn = static_cast<Connection*>(event.data.ptr);
                LOG_DEBUG("Connection[{}] receive message",conn->fd());

                uint32_t events = event.events;
                if (events & EPOLLIN) {
                    conn->handleReadEvent();
                }
                if (events & EPOLLOUT) {
                    conn->handleWriteEvent();
                }
                if (events & (EPOLLERR | EPOLLHUP | EPOLLRDHUP)) {
                    conn->notify_error();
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


public:
    Acceptor* server_;
    Epoller poller_;
    Timer* timer{nullptr};
    int port_ = 12000;
    mem::ObjectPool conn_pool_{sizeof(Connection)};
    mem::MemoryPool body_pool_;   // body chunk 内存池（每线程/Looper 一个）

    // 最少连接计数：主线程分发时 +1，worker 断开/setup 失败时 -1（含 in-flight）
    std::atomic<std::size_t> active_conns_{0};
    MpscQueue<int> pending_connections_;
    int wakeup_fd_{-1};
    std::atomic<bool> wakeup_pending_{false};
    Handler wakeup_handler_;
};
