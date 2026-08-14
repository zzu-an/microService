//
// Created by an on 2026/8/14.
//
#include "socket/connection.hh"

#include "event/looper.hh"

void Connection::enabled_read_event(std::coroutine_handle<> h) {
    if (!setReadHandle(h)) AS_UNLIKELY{
        logicAssert(false,"多个读者同时读入，目前不允许，后期看看能否加");
    };
    tls_ctx->looper->add_event(fd_,Handler::get_enableRead_event(true),this);
}
