/************************************************************************
* 文件名：handler.hh
 *
 * 描述：
 *   - None
 * 接口：
 *   - 这个是对listen_server_fd的封装
 ************************************************************************/



#pragma once
#include "handler.hh"
#include <sys/socket.h>
#include <string>

class Acceptor : public Handler {
public:
    Acceptor(const std::string& ip, uint16_t port);
    ~Acceptor();

    // 启动监听
    bool listen(int backlog = SOMAXCONN);
    // 接收新连接，返回新fd，失败返回-1
    int accept(std::string* peer_ip = nullptr, uint16_t* peer_port = nullptr) const;
    // 关闭监听fd
    void close();

    std::string getIp() {
        return ip_;
    }
    uint16_t getPort() const {
        return port_;
    }

    [[nodiscard]] bool listen_status() const {
        return listening_;
    }
private:
    std::string ip_;
    uint16_t port_;
    bool listening_ = false;
};
