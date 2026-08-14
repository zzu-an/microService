//
// Created by an on 2026/8/14.
//
#include "socket/connection.hh"

#include "event/looper.hh"

void Connection::enabled_read_event(std::coroutine_handle<> h) {
    tls_ctx->looper->add_event(fd_,Handler::get_enableReadWrite_event(true),this);
}
