/************************************************************************
 * 文件名：http1_session.hh
 * 
 * 描述：
 *   - None 
 * 接口：
 *   - None
 ************************************************************************/
#pragma once
#include "session.hh"
#include "socket/connection.hh"
#include "timer/timer_util.hh"

struct Http1Session : Session {
    Lazy<void> run(Connection &conn) override {
        conn.input_.ensureWritable(SingleMessageSize);
        auto buf = conn.input_.writableSpan();
        co_await Sleep(1000);
        size_t n = co_await conn.read(buf);
        if (n==0) {
            co_return;
        }
        std::string_view view(
            reinterpret_cast<const char*>(conn.input_.readableSpan().data()),
            conn.input_.readableSpan().size()
        );
        LOG_DEBUG("当前接收到的信息是:{}",view);
        conn.input_.commit(n);
        // TODO:通过中间件 接入路由 然后给业务处理
    };
};
