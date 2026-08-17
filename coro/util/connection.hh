/************************************************************************
 * 文件名：connection.hh
 * 
 * 描述：
 *   - None 
 * 接口：
 *   - None
 ************************************************************************/
#pragma once
#include "event/looper.hh"
#include "socket/connection.hh"
using ReadState = Connection::ReadState;
using WriteState = Connection::WriteState;


struct WaitReadAwaiter {
    explicit WaitReadAwaiter(Connection& conn)
    : conn_(conn) {}

    bool await_ready() const noexcept {
        return conn_.input_.readableBytes()>0
            || conn_.read_state_.state == ReadState::State::Eof
            || conn_.read_state_.state == ReadState::State::Error;
    }

    void await_suspend(std::coroutine_handle<> h) {
        auto& waiter = conn_.read_state_;

        logicAssert(
            !waiter.active,
            "multiple input waiters are not supported"
        );

        waiter.handle = h;
        waiter.active = true;
    }

    [[nodiscard]] std::tuple<size_t,uint8_t> await_resume() const {
        return {conn_.input_.readableBytes(),static_cast<uint8_t>(conn_.read_state_.state)};
    }

private:
    Connection& conn_;
};


struct WaitWriteAwaiter {
    explicit WaitWriteAwaiter(Connection& conn)
    : conn_(conn) {}

    bool await_ready() const noexcept {
        return conn_.flushOutput() || conn_.output_.readableBytes()== 0
        || conn_.write_state_.state == WriteState::State::Eof
        || conn_.write_state_.state == WriteState::State::Error;
    }

    void await_suspend(std::coroutine_handle<> h) {
        auto& waiter = conn_.write_state_;
        logicAssert(
            !waiter.active,
            "multiple write waiters are not supported"
        );

        waiter.handle = h;
        waiter.active = true;

        // 把poller 对 EPOLLOUT 监听
        if (!conn_.has_event(EPOLLOUT)) {
            conn_.add_event(EPOLLOUT);
            tls_ctx->looper->add_event(conn_.fd(),conn_.events(),&conn_);
        }
    }

    [[nodiscard]] std::tuple<size_t,uint8_t> await_resume() const {
        return {conn_.output_.readableBytes(),static_cast<uint8_t>(conn_.write_state_.state)};
    }

private:
    Connection& conn_;
};