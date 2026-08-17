//
// Created by an on 2026/8/16.
//
#include "http1_session.hh"

#include "coro/util/connection.hh"

Lazy<void> Http1Session::run(Connection &conn) {
    while (true) {
        LOG_DEBUG("准备读取数据");
        // co_await Sleep(1000);
        auto [n,uState] = co_await WaitReadAwaiter(conn);
        auto state = static_cast<Connection::ReadState::State>(uState);
        if (state == Connection::ReadState::State::Error) {
            throw std::runtime_error("io读取异常");
            co_return;
        }else if (n==0 && state == Connection::ReadState::State::Eof) {
            // 说明连接被关闭 且全部消费
            LOG_DEBUG("连接被销毁");
            tls_ctx->looper->remove_conn(std::move(conn));
            co_return;
        }



        std::string_view view(
            reinterpret_cast<const char*>(conn.input_.data(conn.input_.readPos_)),
            n
        );
        // TODO:通过中间件 接入路由 然后给业务处理
        LOG_DEBUG("当前接收到的信息长度为:{},\t 内容是:{}",n,view);
        std::string res = std::string("回复:" ) + std::string(view);
        conn.input_.consume(n);


        auto& output_ = conn.output_;
        output_.ensureWritable(SingleMessageSize);
        auto range = output_.writableSpan();
        std::span<std::byte> buf{output_.data(range.offset),range.length};
        std::memcpy(buf.data(),res.data(),res.size());
        output_.commit(res.size());

        {
            auto [n,uState] = co_await WaitWriteAwaiter(conn);
            auto state = static_cast<Connection::WriteState::State>(uState);
            if (state == Connection::WriteState::State::Error) {
                throw std::runtime_error("io读取异常");
                co_return;
            }else if (n==0 && state == Connection::WriteState::State::Eof) {
                // 说明连接被关闭 且全部消费
                LOG_DEBUG("连接被销毁");
                tls_ctx->looper->remove_conn(std::move(conn));
                co_return;
            }

        }

    }
}
