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
            poller_.add(server_->fd(),Handler::get_enableRead_event(false),server_);
        }

        timer = new Timer();
        poller_.add(timer->fd(),Handler::get_enableRead_event(),timer);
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
                    auto st = poller_.add(conn->fd(),Handler::get_enableRead_event(true),conn);
                    if (!st) {
                        close(cli_fd);
                        conn_pool_.destroy(conn);
                    }else {
                        LOG_INFO("{} 被进入连接",cli_addr);
                    }
                }
            }else if (type == Handler::FdType::client_fd){
                auto* conn = static_cast<Connection*>(event.data.ptr);
                LOG_DEBUG("Connection[{}] receive message",conn->fd());
                
                char buffer[1024];
                while (true) {
                    ssize_t n = recv(conn->fd(),buffer,1024,0);
                    if (n>0) {
                        std::string_view s(buffer,n);
                        std::cout<<"收到消息:"<<s<<std::endl;
                        LOG_INFO("{}",s);
                    }else if (n==0) {
                        // 这里只有断开连接才会到这里
                        LOG_DEBUG("receive end!");
                        poller_.del(conn->fd());
                        close(conn->fd());
                        conn_pool_.destroy(conn);
                        break;
                    }else {
                        if (errno == EAGAIN || errno == EWOULDBLOCK) {
                            // 当前没有数据可读 或者 即将阻塞 会进入这里
                            break;
                        }else if (errno == EINTR) {
                            continue;
                        }else {
                            LOG_DEBUG("出现Error, errno={}", errno);
                            poller_.del(conn->fd());
                            close(conn->fd());
                            conn_pool_.destroy(conn);
                            break;
                        }
                    }
                }
            }else if (type == Handler::FdType::time_fd) {
                // LOG_DEBUG("event from time_fd");

                timer->handle_timer_event();
            }else {

            }
        }
    }


private:
    Acceptor* server_;
    Epoller poller_;
    Timer* timer{nullptr};
    int port_ = 12000;
    mem::ObjectPool conn_pool_{sizeof(Connection)};
};