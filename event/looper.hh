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
#include "timer/time_util.hh"
#include "socket/acceptor.hh"
#include "log/log_interface.hh"
#include "socket/connection.hh"
// auto server_ = Acceptor("127.0.0.1",port);
// if (!server_.listen()) throw std::runtime_error("端口监听失败");


class Looper {
public:
    Looper(Acceptor& server):server_(server){}

    void init() {
        if (!server_.listen_status())throw std::runtime_error("服务器没开启监听");
        poller_ = Epoller(1024);
        poller_.add(server_.fd(),Handler::get_enableRead_event(false),&server_);
    }

    void event_loop() {
        int events_count = poller_.run();
        int listen_fd = server_.fd();
        for (int i=0;i<events_count;i++) {
            auto event = poller_.get_event(i);
            auto type = static_cast<Handler*>(event.data.ptr)->type();
            if (type==Handler::FdType::accept_fd) {
                LOG_DEBUG("[New Connection] on listen_fd");
                while (true) {
                    std::string cli_addr{};
                    uint16_t port{};
                    auto cli_fd = server_.accept(&cli_addr,&port);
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

            }else if (type == Handler::FdType::event_fd) {
                LOG_DEBUG("event from event_fd");

            }else {

            }
        }
    }


private:
    Acceptor& server_;
    Epoller poller_;
    int port_ = 12000;
    mem::ObjectPool conn_pool_{sizeof(Connection)};
};