//
// Created by an on 2026/8/13.
//

#include <cassert>
#include <iostream>
#include <string>
#include <string_view>

#include "gtest/gtest.h"
#include "analysis/http_parse.h"

using Parser = HttpRequestParser;

TEST(HttpParse,test_basic_get) {
    std::cout << "[TEST] basic GET\n";

    std::string buffer =
        "GET /index.html HTTP/1.1\r\n"
        "Host: example.com\r\n"
        "Connection: keep-alive\r\n"
        "\r\n";

    Parser parser;

    auto result = parser.parse(buffer);

    assert(result.status == Parser::Status::RequestLineDone);

    assert(parser.method() == Parser::Method::Get);
    assert(parser.method_slice().view(buffer) == "GET");
    assert(parser.uri().view(buffer) == "/index.html");
    assert(parser.http_major() == 1);
    assert(parser.http_minor() == 1);

    result = parser.parse(buffer);

    assert(result.status == Parser::Status::HeaderDone);

    {
        const auto& h = parser.current_header();

        assert(h.name.view(buffer) == "Host");
        assert(h.value.view(buffer) == "example.com");

        std::string lower(
            h.lowercase_name.data(),
            std::min(
                h.lowercase_length,
                h.lowercase_name.size()
            )
        );

        assert(lower == "host");
    }

    result = parser.parse(buffer);

    assert(result.status == Parser::Status::HeaderDone);

    {
        const auto& h = parser.current_header();

        assert(h.name.view(buffer) == "Connection");
        assert(h.value.view(buffer) == "keep-alive");
    }

    result = parser.parse(buffer);

    assert(result.status == Parser::Status::HeadersDone);

    std::cout << "  PASS\n";
}

TEST(HttpParse,test_query_string) {
    std::cout << "[TEST] query string\n";

    std::string buffer =
        "GET /search?q=nginx&page=1 HTTP/1.1\r\n"
        "Host: localhost\r\n"
        "\r\n";

    Parser parser;

    auto result = parser.parse(buffer);

    assert(result.status == Parser::Status::RequestLineDone);

    assert(parser.uri().view(buffer) ==
           "/search?q=nginx&page=1");

    assert(parser.args().view(buffer) ==
           "q=nginx&page=1");

    std::cout << "  PASS\n";
}

TEST(HttpParse,test_post) {
    std::cout << "[TEST] POST\n";

    std::string buffer =
        "POST /api/user HTTP/1.1\r\n"
        "Content-Length: 10\r\n"
        "\r\n";

    Parser parser;

    auto result = parser.parse(buffer);

    assert(result.status == Parser::Status::RequestLineDone);

    assert(parser.method() == Parser::Method::Post);
    assert(parser.uri().view(buffer) == "/api/user");

    result = parser.parse(buffer);

    assert(result.status == Parser::Status::HeaderDone);

    const auto& h = parser.current_header();

    assert(h.name.view(buffer) == "Content-Length");
    assert(h.value.view(buffer) == "10");

    std::string lower(
        h.lowercase_name.data(),
        std::min(
            h.lowercase_length,
            h.lowercase_name.size()
        )
    );

    assert(lower == "content-length");

    std::cout << "  hash(content-length) = "
              << h.hash << '\n';

    std::cout << "  PASS\n";
}

TEST(HttpParse,test_incremental_request_line) {
    std::cout << "[TEST] incremental request line\n";

    Parser parser;
    std::string buffer;

    buffer += "GET /ind";

    auto result = parser.parse(buffer);

    assert(result.status == Parser::Status::NeedMore);

    buffer += "ex.html HT";

    result = parser.parse(buffer);

    assert(result.status == Parser::Status::NeedMore);

    buffer += "TP/1.";

    result = parser.parse(buffer);

    assert(result.status == Parser::Status::NeedMore);

    buffer += "1\r";

    result = parser.parse(buffer);

    assert(result.status == Parser::Status::NeedMore);

    buffer += "\n";

    result = parser.parse(buffer);

    assert(result.status == Parser::Status::RequestLineDone);

    assert(parser.method() == Parser::Method::Get);
    assert(parser.uri().view(buffer) == "/index.html");
    assert(parser.http_major() == 1);
    assert(parser.http_minor() == 1);

    std::cout << "  PASS\n";
}

TEST(HttpParse,test_incremental_headers) {
    std::cout << "[TEST] incremental headers\n";

    Parser parser;

    std::string buffer =
        "GET / HTTP/1.1\r\n";

    auto result = parser.parse(buffer);

    assert(result.status == Parser::Status::RequestLineDone);

    /*
     * 第一次只给 Header Name 的一部分：
     *
     * Conten
     */
    buffer += "Conten";

    result = parser.parse(buffer);

    assert(result.status == Parser::Status::NeedMore);

    /*
     * 接着补：
     *
     * t-Length: 123
     */
    buffer += "t-Length: 123";

    result = parser.parse(buffer);

    assert(result.status == Parser::Status::NeedMore);

    /*
     * 补 CR
     */
    buffer += "\r";

    result = parser.parse(buffer);

    assert(result.status == Parser::Status::NeedMore);

    /*
     * 补 LF
     */
    buffer += "\n";

    result = parser.parse(buffer);

    assert(result.status == Parser::Status::HeaderDone);

    {
        const auto& h = parser.current_header();

        assert(h.name.view(buffer) == "Content-Length");
        assert(h.value.view(buffer) == "123");
    }

    /*
     * Header 结束空行也拆开。
     */
    buffer += "\r";

    result = parser.parse(buffer);

    assert(result.status == Parser::Status::NeedMore);

    buffer += "\n";

    result = parser.parse(buffer);

    assert(result.status == Parser::Status::HeadersDone);

    std::cout << "  PASS\n";
}

TEST(HttpParse,test_header_trailing_spaces) {
    std::cout << "[TEST] header trailing spaces\n";

    std::string buffer =
        "GET / HTTP/1.1\r\n"
        "Host: example.com      \r\n"
        "\r\n";

    Parser parser;

    auto result = parser.parse(buffer);

    assert(result.status == Parser::Status::RequestLineDone);

    result = parser.parse(buffer);

    assert(result.status == Parser::Status::HeaderDone);

    const auto& h = parser.current_header();

    assert(h.name.view(buffer) == "Host");

    /*
     * 尾部空格应该被去掉。
     */
    assert(h.value.view(buffer) == "example.com");

    std::cout << "  PASS\n";
}

TEST(HttpParse,test_header_middle_spaces) {
    std::cout << "[TEST] header middle spaces\n";

    std::string buffer =
        "GET / HTTP/1.1\r\n"
        "X-Test: hello    world\r\n"
        "\r\n";

    Parser parser;

    auto result = parser.parse(buffer);

    assert(result.status == Parser::Status::RequestLineDone);

    result = parser.parse(buffer);

    assert(result.status == Parser::Status::HeaderDone);

    const auto& h = parser.current_header();

    assert(h.name.view(buffer) == "X-Test");

    /*
     * 中间空格不能被删除。
     */
    assert(h.value.view(buffer) == "hello    world");

    std::cout << "  PASS\n";
}

TEST(HttpParse,test_lowercase_header) {
    std::cout << "[TEST] lowercase header\n";

    std::string buffer =
        "GET / HTTP/1.1\r\n"
        "CoNtEnT-LeNgTh: 100\r\n"
        "\r\n";

    Parser parser;

    auto result = parser.parse(buffer);

    assert(result.status == Parser::Status::RequestLineDone);

    result = parser.parse(buffer);

    assert(result.status == Parser::Status::HeaderDone);

    const auto& h = parser.current_header();

    /*
     * 原始字符串依然保留。
     */
    assert(h.name.view(buffer) == "CoNtEnT-LeNgTh");

    /*
     * lowercase_name 应该统一变成小写。
     */
    std::string lower(
        h.lowercase_name.data(),
        std::min(
            h.lowercase_length,
            h.lowercase_name.size()
        )
    );

    assert(lower == "content-length");

    std::cout << "  PASS\n";
}

TEST(HttpParse,test_invalid_method) {
    std::cout << "[TEST] invalid method\n";

    /*
     * method 里有非法字符 @
     */
    std::string buffer =
        "GE@T / HTTP/1.1\r\n"
        "\r\n";

    Parser parser;

    auto result = parser.parse(buffer);

    assert(result.status == Parser::Status::Error);

    std::cout << "  PASS\n";
}

TEST(HttpParse,test_invalid_http_version) {
    std::cout << "[TEST] invalid HTTP version\n";

    std::string buffer =
        "GET / HTXP/1.1\r\n"
        "\r\n";

    Parser parser;

    auto result = parser.parse(buffer);

    assert(result.status == Parser::Status::Error);

    std::cout << "  PASS\n";
}

TEST(HttpParse,test_invalid_header_name) {
    std::cout << "[TEST] invalid header name\n";

    std::string buffer =
        "GET / HTTP/1.1\r\n"
        "Bad Header: xxx\r\n"
        "\r\n";

    Parser parser;

    auto result = parser.parse(buffer);

    assert(result.status == Parser::Status::RequestLineDone);

    result = parser.parse(buffer);

    /*
     * Header Name 中出现空格，应当失败。
     */
    assert(result.status == Parser::Status::Error);

    std::cout << "  PASS\n";
}

TEST(HttpParse,test_many_headers) {
    std::cout << "[TEST] many headers\n";

    std::string buffer =
        "GET /api HTTP/1.1\r\n"
        "Host: localhost\r\n"
        "Accept: text/html\r\n"
        "User-Agent: mini-http-test\r\n"
        "Connection: keep-alive\r\n"
        "X-Test: abc\r\n"
        "\r\n";

    Parser parser;

    auto result = parser.parse(buffer);

    assert(result.status == Parser::Status::RequestLineDone);

    int header_count = 0;

    while (true) {
        result = parser.parse(buffer);

        if (result.status == Parser::Status::HeaderDone) {
            ++header_count;

            const auto& h = parser.current_header();

            std::cout
                << "    "
                << h.name.view(buffer)
                << ": "
                << h.value.view(buffer)
                << '\n';

            continue;
        }

        if (result.status == Parser::Status::HeadersDone) {
            break;
        }

        assert(false && "unexpected parser status");
    }

    assert(header_count == 5);

    std::cout << "  PASS\n";
}