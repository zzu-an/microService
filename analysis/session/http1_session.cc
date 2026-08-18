//
// Created by an on 2026/8/16.
//
#include "http1_session.hh"

#include "coro/util/connection.hh"
#include "proto/test.pb.h"
#include <algorithm>
#include <cstring>
#include <string>

#include "pool/thread/thread_pool.hh"
#include "routes/routes.hh"

namespace {

constexpr std::size_t kInlineBodyThreshold = 4096;  // 小 body 直接内联 input_ 的阈值

std::string_view inputView(Connection& conn) {
    auto r = conn.input_.readableRange();
    return {
        reinterpret_cast<const char*>(conn.input_.data(r.offset)),
        r.length
    };
}

// 在 HeaderDone 时从 current_header 里解析 Content-Length（若为 content-length 字段）
bool tryParseContentLength(const HttpRequestParser::Header& h,
                           std::string_view buffer,
                           std::size_t& out) {
    std::string_view name(h.lowercase_name.data(), h.lowercase_length);
    if (name != "content-length") {
        return false;
    }

    auto v = h.value.view(buffer);
    std::size_t n = 0;
    for (char c : v) {
        if (c < '0' || c > '9') {
            return false;
        }
        n = n * 10 + static_cast<std::size_t>(c - '0');
    }
    out = n;
    return true;
}

const char* methodName(HttpRequestParser::Method m) {
    switch (m) {
        case HttpRequestParser::Method::Get:     return "GET";
        case HttpRequestParser::Method::Post:    return "POST";
        case HttpRequestParser::Method::Put:     return "PUT";
        case HttpRequestParser::Method::Delete:  return "DELETE";
        case HttpRequestParser::Method::Head:    return "HEAD";
        case HttpRequestParser::Method::Options: return "OPTIONS";
        case HttpRequestParser::Method::Patch:   return "PATCH";
        default:                                 return "UNKNOWN";
    }
}

} // namespace

Lazy<void> Http1Session::run(Connection &conn) {
    while (true) {
        // 重置 parser，准备处理下一个请求（keep-alive）
        parser = HttpRequestParser{};

        // ===== 1. header 阶段：增量解析，header 驻留 input_ =====
        std::size_t content_length = 0;
        std::size_t header_len = 0;
        std::size_t seen = 0;
        bool header_complete = false;

        while (!header_complete) {
            auto view = inputView(conn);
            auto result = parser.parse(view);

            switch (result.status) {
                case HttpRequestParser::Status::RequestLineDone:
                    seen = result.consumed;
                    continue;

                case HttpRequestParser::Status::HeaderDone: {
                    std::size_t cl = 0;
                    if (tryParseContentLength(parser.current_header(), view, cl)) {
                        content_length = cl;
                    }
                    seen = result.consumed;
                    continue;
                }

                case HttpRequestParser::Status::HeadersDone:
                    header_len = result.consumed;
                    header_complete = true;
                    break;

                case HttpRequestParser::Status::Error:
                    LOG_WARN("HTTP 解析错误，关闭连接");
                    tls_ctx->looper->remove_conn(conn);
                    co_return;

                case HttpRequestParser::Status::NeedMore: {
                    seen = result.consumed;
                    auto [n, uState] = co_await WaitReadAwaiter(conn, seen);
                    auto state = static_cast<Connection::ReadState::State>(uState);
                    if (state == Connection::ReadState::State::Error) {
                        LOG_WARN("header 读取异常，关闭连接");
                        tls_ctx->looper->remove_conn(conn);
                        co_return;
                    }
                    if (n <= seen && state == Connection::ReadState::State::Eof) {
                        LOG_DEBUG("连接被关闭");
                        tls_ctx->looper->remove_conn(conn);
                        co_return;
                    }
                    continue;
                }
            }
        }

        // 构造请求（header 切片指向 input_，尚未 consume）
        std::size_t base = conn.input_.readableRange().offset;
        std::string uri_str(parser.uri().view(inputView(conn)));

        HttpRequest req{};
        req.header.block = {base, header_len};
        req.header.method = parser.method();
        req.header.uri = parser.uri();
        req.header.args = parser.args();
        req.header.http_major = parser.http_major();
        req.header.http_minor = parser.http_minor();
        req.header.content_length = content_length;

        // header 后已经到达的 body 字节数
        std::size_t avail = conn.input_.readableBytes() - header_len;

        // ===== 2. body 阶段 =====
        if (content_length == 0) {
            conn.input_.consume(header_len);
        } else if (content_length <= kInlineBodyThreshold && avail >= content_length) {
            // 小 body：已完整到达，直接内联 input_（零拷贝）
            req.body.is_inline = true;
            req.body.inline_range = {base + header_len, content_length};
        } else {
            // 大 body：拷贝首读残留，随后零拷贝直读进池化 chunk
            req.body.is_inline = false;
            mem::MemoryPool& pool = tls_ctx->looper->body_pool_;
            req.body.chunk = mem::Slice(&pool, content_length);

            std::size_t copied = std::min(avail, content_length);
            if (copied > 0) {
                auto* src = conn.input_.data(base + header_len);
                std::memcpy(req.body.chunk.writable_data(), src, copied);
                req.body.chunk.set_length(copied);
            }
            conn.input_.consume(header_len + copied);

            std::size_t remaining = content_length - copied;
            if (remaining > 0) {
                auto* body_base = req.body.chunk.writable_data();
                conn.body_target_.data = reinterpret_cast<std::byte*>(body_base + copied);
                conn.body_target_.capacity = remaining;
                conn.direct_read_ = true;

                std::size_t total_body = copied;
                while (remaining > 0) {
                    std::size_t prev_cap = conn.body_target_.capacity;
                    uint8_t uState = co_await WaitBodyAwaiter(conn);
                    std::size_t got = prev_cap - conn.body_target_.capacity;
                    auto state = static_cast<Connection::ReadState::State>(uState);

                    if (state == Connection::ReadState::State::Error) {
                        LOG_WARN("body 读取异常，关闭连接");
                        tls_ctx->looper->remove_conn(conn);
                        co_return;
                    }
                    if (got == 0 && state == Connection::ReadState::State::Eof) {
                        LOG_WARN("body 不完整（提前 EOF），关闭连接");
                        tls_ctx->looper->remove_conn(conn);
                        co_return;
                    }

                    remaining -= got;
                    total_body += got;
                }
                req.body.chunk.set_length(total_body);

                conn.direct_read_ = false;
                conn.body_target_ = {};
            }
        }

        // ===== 3. 交给业务处理（占位：echo 摘要）=====
        // TODO: 通过中间件接入路由
        mem::Slice body_slice;
        if (req.body.is_inline) {
            // 小 body 内联：非拥有视图指向 input_
            auto* p = reinterpret_cast<uint8_t*>(
                conn.input_.data(req.body.inline_range.offset)
            );
            body_slice = mem::Slice::view(p, req.body.inline_range.length);
        } else if (content_length > 0) {
            // 大 body：转移 chunk 所有权
            body_slice = std::move(req.body.chunk);
        }

        std::string_view preview;
        if (!body_slice.empty()) {
            preview = {
                reinterpret_cast<const char*>(body_slice.data()),
                std::min<std::size_t>(body_slice.length(), 32)
            };
        }
        LOG_DEBUG("请求: method={} uri={} body_len={} mode={} body_preview={}",
                  methodName(req.header.method),
                  uri_str,
                  content_length,
                  req.body.is_inline ? "inline" : (content_length == 0 ? "none" : "chunk"),
                  preview);

        // 回显摘要（不 echo 完整 body，避免超大 body 撑爆 16KB 固定 output_）
        std::string payload = "method=";
        payload += methodName(req.header.method);
        payload += " body_len=" + std::to_string(content_length);
        payload += " mode=";
        payload += req.body.is_inline ? "inline" : (content_length == 0 ? "none" : "chunk");

        // std::string resp = "HTTP/1.1 200 OK\r\nContent-Length: ";
        // resp += std::to_string(payload.size());
        // resp += "\r\n\r\n";
        // resp += payload;

        RequestContext context {};

        myapp::Response response;
        std::string resp;
        auto it = Routes::actions_.find(uri_str);
        if (it == Routes::actions_.end()) {
            LOG_DEBUG("不存在的路由");
            response.set_code(400);
            response.set_message("url not exist");
            response.set_data("hello protobuf");
            response.SerializeToString(&resp);
        }else {
            auto func = it->second;

            auto res = co_await func(nullptr,context,std::move(body_slice));
            if (res.value->typeId() == TypeInfo<int>::id()) {
                LOG_DEBUG("当前是int类型");
                response.set_code(200);
                response.set_message("ok");
                response.set_data(std::to_string(dynamic_cast<Result<int>*>(res.value.get())->value));
                response.SerializeToString(&resp);
            }
        }

        conn.output_.ensureWritable(resp.size());
        auto range = conn.output_.writableSpan();
        std::span<std::byte> buf{conn.output_.data(range.offset), range.length};
        std::memcpy(buf.data(), resp.data(), resp.size());
        conn.output_.commit(resp.size());

        {
            auto [n, uState] = co_await WaitWriteAwaiter(conn);
            auto state = static_cast<Connection::WriteState::State>(uState);
            if (state == Connection::WriteState::State::Error) {
                LOG_WARN("写出异常，关闭连接");
                tls_ctx->looper->remove_conn(conn);
                co_return;
            }
            (void)n;
        }

        // 内联 body：handler 处理完后统一消费 input_
        if (req.body.is_inline) {
            conn.input_.consume(header_len + content_length);
        }
    }
}
