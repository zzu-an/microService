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
    // watermark: 已消费（已看过）的字节数，等待 input_ 可读字节数超过它。
    // header 阶段不 consume，靠 watermark 区分「新到数据」与「已解析但未消费的数据」。
    explicit WaitReadAwaiter(Connection& conn, std::size_t watermark = 0)
    : conn_(conn), watermark_(watermark) {}

    /// 声明自身具备 Executor 能力，避免被 coAwait 包装成 ViaAsyncAwaiter
    auto coAwait(Executor*) { return std::move(*this); }

    bool await_ready() const noexcept {
        return conn_.input_.readableBytes()>watermark_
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
    std::size_t watermark_;
};


struct WaitBodyAwaiter {
    explicit WaitBodyAwaiter(Connection& conn)
    : conn_(conn) {}

    auto coAwait(Executor*) { return std::move(*this); }

    bool await_ready() const noexcept {
        return conn_.read_state_.state == ReadState::State::Eof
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

    // 返回状态；本次落到 chunk 的字节数由调用方用 body_target_.capacity 差值计算
    [[nodiscard]] uint8_t await_resume() const {
        return static_cast<uint8_t>(conn_.read_state_.state);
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

     bool await_suspend(std::coroutine_handle<> h) {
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
            if (!tls_ctx->looper->mod_event(conn_.fd(),conn_.events(),&conn_)) {
                conn_.del_event(EPOLLOUT);
                waiter.state = WriteState::State::Error;
                waiter.handle = {};
                waiter.active = false;
                return false;
            }
        }
        return true;
    }

    [[nodiscard]] std::tuple<size_t,uint8_t> await_resume() const {
        return {conn_.output_.readableBytes(),static_cast<uint8_t>(conn_.write_state_.state)};
    }

private:
    Connection& conn_;
};
