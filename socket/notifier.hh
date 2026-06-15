/************************************************************************
 * 文件名：notifier.hh
 * 
 * 描述：
 *   - None 
 * 接口：
 *   - 这个是为了 其他线程通知某个线程 进行的通知fd的封装
 ************************************************************************/
#pragma once
#include "handler.hh"

class Notifier : public Handler {
public:
    Notifier(int fd):Handler(fd,FdType::event_fd){}

    bool listen();

    void notify(uint64_t count);

    uint64_t wakeup();

private:
    int init();
    uint64_t thread_id_;
};

