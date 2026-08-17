//
// Created by an on 2026/8/14.
//
#include "socket/connection.hh"

#include "event/looper.hh"

// void Connection::enabled_read_event(std::coroutine_handle<> h) {
//     this->mod_event(EPOLLIN | EPOLLET);
//     tls_ctx->looper->add_event(fd_,events(),this);
// }
void Connection::handleWriteEvent() {
    auto flag =  flushOutput();
    switch (write_state_.state) {
        case WriteState::State::Open: {
            if (flag) {
                del_event(EPOLLOUT);
                tls_ctx->looper->mod_event(fd(),events(),this);
                notify_writable();
            }
            break;
        }
        case WriteState::State::Eof:
        case WriteState::State::Error: {
            del_event(EPOLLOUT);
            tls_ctx->looper->mod_event(fd(),events(),this);
            notify_writable();
            break;
        }
    }

};
