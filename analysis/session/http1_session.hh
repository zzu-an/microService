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
#include "pool/memory/slice.hh"
#include "socket/connection.hh"

// 一次请求的解析结果。
// header 与「小 body」直接驻留 conn.input_，用 TBuffer::Range 引用（零拷贝）；
// 「大 body」放进内存池分配的 mem::Slice（RAII 自动归还池）。
struct HttpRequest {
    struct Header {
        TBuffer::Range block{};              // 整个 header 块（请求行+头部）在 input_ 中的区间
        HttpRequestParser::Method method{HttpRequestParser::Method::Unknown};
        HttpRequestParser::Slice uri{};
        HttpRequestParser::Slice args{};
        int http_major{0};
        int http_minor{0};
        std::size_t content_length{0};
    };
    Header header{};

    struct Body {
        bool is_inline{false};               // true=内联 input_；false=池化 chunk
        TBuffer::Range inline_range{};       // is_inline 时有效，指向 input_
        mem::Slice chunk{};                  // !is_inline 时有效
    };
    Body body{};
};

struct Http1Session : Session {
    HttpRequestParser parser;
    Lazy<void> run(Connection &conn) override;
};
