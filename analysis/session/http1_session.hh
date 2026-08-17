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
#include "analysis/http_parse.h"
#include "pool/memory/memory_pool.hh"
#include "socket/connection.hh"

/*
Lazy<void> Http1Session::run(Connection& conn) {
    while (true) {
        auto result =
            parser.parse(conn.input_.readableSpan());

        if (result.complete()) {
            conn.input_.consume(result.consumed);

            co_await handleRequest(result.request);

            continue;
        }

        if (!co_await conn.waitInput()) {
            co_return;
        }
    }
}
 */

// body使用chunk处理
struct HttpRequest {
    // Header部分 直接在input_里不动指针
    // 在 buffer 里的位置 Range
    struct Header{};
    struct BodyChunk {
        mem::MemoryPool::AllocResult chunk;
        BodyChunk* next;
    };


    Header header;
    TBuffer::Range body_start;
    BodyChunk body_next;
    HttpRequest* next;
};

struct Http1Session : Session {
    HttpRequest requests{};
    HttpRequestParser parser;
    Lazy<void> run(Connection &conn) override;
};
