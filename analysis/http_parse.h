#pragma once

/*
1. 增量状态机 就是争取只扫描一遍！
2. method整型比较
3. 路由 正常情况(位图确定) 与 特殊情况分开处理    URI normalization。？？
4. Header大小写不敏感 所以先全变成小写  用映射可以两个用途：小写 + 有效
5. Header hash比较 快速确定字段
6. 零分配 只记指针
7. 常见的Header字段储存在结构体中
 */

#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <string_view>

class HttpRequestParser {
public:
    enum class Method {
        Get,
        Post,
        Put,
        Delete,
        Head,
        Options,
        Patch,
        Unknown
    };

    enum class Status {
        NeedMore,
        RequestLineDone,
        HeaderDone,
        HeadersDone,
        Error
    };

    enum class RequestState {
        Start,

        Method,
        SpacesBeforeUri,

        AfterSlashInUri,
        CheckUri,
        Uri,

        HttpH,
        HttpHT,
        HttpHTT,
        HttpHTTP,
        HttpSlash,

        FirstMajorDigit,
        MajorDigit,
        FirstMinorDigit,
        MinorDigit,

        SpacesAfterVersion,
        AlmostDone
    };

    struct Slice {
        std::size_t begin = 0;
        std::size_t end = 0;

        bool empty() const noexcept {
            return begin == end;
        }

        std::string_view view(std::string_view buffer) const noexcept {
            if (end < begin || end > buffer.size()) {
                return {};
            }

            return buffer.substr(begin, end - begin);
        }
    };

    struct Header {
        Slice name;
        Slice value;

        uint32_t hash = 0;

        std::array<char, 32> lowercase_name{};
        std::size_t lowercase_length = 0;
    };

    struct Result {
        Status status = Status::NeedMore;

        // parser 总共已经消费到哪个位置。
        std::size_t consumed = 0;
    };

public:
    HttpRequestParser() = default;

    Result parse(std::string_view buffer) {
        while (pos_ < buffer.size()) {
            if (!request_line_done_) {
                auto rc = parse_request_line(buffer);

                if (rc.status != Status::RequestLineDone) {
                    return rc;
                }

                request_line_done_ = true;

                // 为了方便调用者观察阶段。
                return rc;
            }

            auto rc = parse_header(buffer);

            if (rc.status != Status::NeedMore) {
                return rc;
            }
        }

        return {
            .status = Status::NeedMore,
            .consumed = pos_
        };
    }

public:
    Method method() const noexcept {
        return method_type_;
    }

    Slice method_slice() const noexcept {
        return method_slice_;
    }

    Slice uri() const noexcept {
        return uri_;
    }

    Slice args() const noexcept {
        return args_;
    }

    int http_major() const noexcept {
        return http_major_;
    }

    int http_minor() const noexcept {
        return http_minor_;
    }

    bool complex_uri() const noexcept {
        return complex_uri_;
    }

    bool quoted_uri() const noexcept {
        return quoted_uri_;
    }

    const Header& current_header() const noexcept {
        return current_header_;
    }

private:
    // ============================================================
    // Request Line
    // ============================================================

    Result parse_request_line(std::string_view buffer) {
        while (pos_ < buffer.size()) {
            const unsigned char ch =
                static_cast<unsigned char>(buffer[pos_]);

            switch (request_state_) {

            // ----------------------------------------------------
            // GET / HTTP/1.1
            // ^
            // ----------------------------------------------------
            case RequestState::Start:
                if (ch == '\r' || ch == '\n') {
                    ++pos_;
                    continue;
                }

                if (!is_method_char(ch)) {
                    return error();
                }

                method_slice_.begin = pos_;
                request_state_ = RequestState::Method;

                ++pos_;
                break;

            // ----------------------------------------------------
            // GET / HTTP/1.1
            //   ^
            // ----------------------------------------------------
            case RequestState::Method:
                if (ch == ' ') {
                    method_slice_.end = pos_;

                    parse_method(buffer);

                    request_state_ =
                        RequestState::SpacesBeforeUri;

                    ++pos_;
                    break;
                }

                if (!is_method_char(ch)) {
                    return error();
                }

                ++pos_;
                break;

            // ----------------------------------------------------
            // GET    /abc HTTP/1.1
            //        ^
            // ----------------------------------------------------
            case RequestState::SpacesBeforeUri:
                if (ch == ' ') {
                    ++pos_;
                    break;
                }

                if (ch != '/') {
                    // 这个 mini 版只支持 origin-form:
                    //
                    // GET /abc HTTP/1.1
                    //
                    // 暂时不支持:
                    //
                    // GET http://example.com/abc HTTP/1.1
                    return error();
                }

                uri_.begin = pos_;

                request_state_ =
                    RequestState::AfterSlashInUri;

                ++pos_;
                break;

            // ----------------------------------------------------
            // /xxx
            //  ^
            //
            // nginx 会特别关注 slash 后面的字符，
            // 因为 /../、//、/%xx 等可能走慢路径。
            // ----------------------------------------------------
            case RequestState::AfterSlashInUri:
                if (is_usual(ch)) {
                    request_state_ =
                        RequestState::CheckUri;

                    ++pos_;
                    break;
                }

                switch (ch) {
                case ' ':
                    uri_.end = pos_;
                    request_state_ = RequestState::HttpH;
                    ++pos_;
                    break;

                case '/':
                    complex_uri_ = true;
                    ++pos_;
                    break;

                case '.':
                    complex_uri_ = true;
                    request_state_ = RequestState::Uri;
                    ++pos_;
                    break;

                case '%':
                    quoted_uri_ = true;
                    request_state_ = RequestState::Uri;
                    ++pos_;
                    break;

                case '?':
                    args_.begin = pos_ + 1;
                    request_state_ = RequestState::Uri;
                    ++pos_;
                    break;

                case '#':
                    complex_uri_ = true;
                    request_state_ = RequestState::Uri;
                    ++pos_;
                    break;

                default:
                    if (is_control(ch)) {
                        return error();
                    }

                    request_state_ =
                        RequestState::CheckUri;

                    ++pos_;
                    break;
                }

                break;

            // ----------------------------------------------------
            // URI fast path
            //
            // /api/users/123
            //
            // 普通字符只做：
            //
            // bitmap test -> ++pos
            //
            // ----------------------------------------------------
            case RequestState::CheckUri:
                if (is_usual(ch)) {
                    ++pos_;
                    break;
                }

                switch (ch) {
                case '/':
                    request_state_ =
                        RequestState::AfterSlashInUri;

                    ++pos_;
                    break;

                case ' ':
                    uri_.end = pos_;

                    if (args_.begin != 0 && args_.end == 0) {
                        args_.end = pos_;
                    }

                    request_state_ =
                        RequestState::HttpH;

                    ++pos_;
                    break;

                case '%':
                    quoted_uri_ = true;

                    request_state_ =
                        RequestState::Uri;

                    ++pos_;
                    break;

                case '?':
                    args_.begin = pos_ + 1;

                    request_state_ =
                        RequestState::Uri;

                    ++pos_;
                    break;

                case '#':
                    complex_uri_ = true;

                    request_state_ =
                        RequestState::Uri;

                    ++pos_;
                    break;

                default:
                    if (is_control(ch)) {
                        return error();
                    }

                    ++pos_;
                    break;
                }

                break;

            // ----------------------------------------------------
            // URI slow path
            // ----------------------------------------------------
            case RequestState::Uri:
                if (ch == ' ') {
                    uri_.end = pos_;

                    if (args_.begin != 0 && args_.end == 0) {
                        args_.end = pos_;
                    }

                    request_state_ =
                        RequestState::HttpH;

                    ++pos_;
                    break;
                }

                if (ch == '%') {
                    quoted_uri_ = true;
                }

                if (ch == '#') {
                    complex_uri_ = true;
                }

                if (is_control(ch)) {
                    return error();
                }

                ++pos_;
                break;

            // ----------------------------------------------------
            // HTTP/1.1
            //
            // 一个字符一个状态。
            //
            // 为什么？
            //
            // 因为跨 recv 时：
            //
            // HTTP
            // HTT
            // HT
            //
            // 都能准确继续。
            // ----------------------------------------------------
            case RequestState::HttpH:
                if (ch != 'H') {
                    return error();
                }

                request_state_ = RequestState::HttpHT;
                ++pos_;
                break;

            case RequestState::HttpHT:
                if (ch != 'T') {
                    return error();
                }

                request_state_ = RequestState::HttpHTT;
                ++pos_;
                break;

            case RequestState::HttpHTT:
                if (ch != 'T') {
                    return error();
                }

                request_state_ = RequestState::HttpHTTP;
                ++pos_;
                break;

            case RequestState::HttpHTTP:
                if (ch != 'P') {
                    return error();
                }
                request_state_ = RequestState::HttpSlash;
                ++pos_;
                break;

            case RequestState::HttpSlash:
                if (ch != '/') {
                    return error();
                }

                request_state_ = RequestState::FirstMajorDigit;
                ++pos_;

                break;

            case RequestState::FirstMajorDigit:
                if (ch < '0' || ch > '9') {
                    return error();
                }

                http_major_ = ch - '0';

                request_state_ =
                    RequestState::MajorDigit;

                ++pos_;
                break;

            case RequestState::MajorDigit:
                if (ch == '.') {
                    request_state_ =
                        RequestState::FirstMinorDigit;

                    ++pos_;
                    break;
                }

                if (ch < '0' || ch > '9') {
                    return error();
                }

                http_major_ =
                    http_major_ * 10 + (ch - '0');

                ++pos_;
                break;

            case RequestState::FirstMinorDigit:
                if (ch < '0' || ch > '9') {
                    return error();
                }

                http_minor_ = ch - '0';

                request_state_ =
                    RequestState::MinorDigit;

                ++pos_;
                break;

            case RequestState::MinorDigit:
                if (ch >= '0' && ch <= '9') {
                    http_minor_ =
                        http_minor_ * 10 + (ch - '0');

                    ++pos_;
                    break;
                }

                if (ch == ' ') {
                    request_state_ =
                        RequestState::SpacesAfterVersion;

                    ++pos_;
                    break;
                }

                if (ch == '\r') {
                    request_state_ =
                        RequestState::AlmostDone;

                    ++pos_;
                    break;
                }

                if (ch == '\n') {
                    ++pos_;

                    return {
                        .status =
                            Status::RequestLineDone,

                        .consumed = pos_
                    };
                }

                return error();

            case RequestState::SpacesAfterVersion:
                if (ch == ' ') {
                    ++pos_;
                    break;
                }

                if (ch == '\r') {
                    request_state_ =
                        RequestState::AlmostDone;

                    ++pos_;
                    break;
                }

                if (ch == '\n') {
                    ++pos_;

                    return {
                        .status =
                            Status::RequestLineDone,

                        .consumed = pos_
                    };
                }

                return error();

            case RequestState::AlmostDone:
                if (ch != '\n') {
                    return error();
                }

                ++pos_;

                return {
                    .status =
                        Status::RequestLineDone,

                    .consumed = pos_
                };
            }
        }

        return need_more();
    }

private:
    // ============================================================
    // Header
    // ============================================================

    enum class HeaderState {
        Start,
        Name,
        SpacesBeforeValue,
        Value,
        SpacesAfterValue,
        AlmostDone,
        HeadersAlmostDone
    };

    Result parse_header(std::string_view buffer) {
        while (pos_ < buffer.size()) {
            const unsigned char ch =
                static_cast<unsigned char>(buffer[pos_]);

            switch (header_state_) {

            // ----------------------------------------------------
            // Host: example.com\r\n
            // ^
            //
            // 或者：
            //
            // \r\n
            //
            // 表示 headers 全部结束。
            // ----------------------------------------------------
            case HeaderState::Start:
                reset_current_header();

                if (ch == '\r') {
                    header_state_ =
                        HeaderState::HeadersAlmostDone;

                    ++pos_;
                    break;
                }

                if (ch == '\n') {
                    ++pos_;

                    return {
                        .status = Status::HeadersDone,
                        .consumed = pos_
                    };
                }

                if (!is_header_name_char(ch)) {
                    return error();
                }

                current_header_.name.begin = pos_;

                consume_header_name_char(ch);

                header_state_ =
                    HeaderState::Name;

                ++pos_;
                break;

            // ----------------------------------------------------
            // Content-Length:
            //        ^
            //
            // 每读一个字符同时：
            //
            // 1. validate
            // 2. lowercase
            // 3. hash
            //
            // ----------------------------------------------------
            case HeaderState::Name:
                if (ch == ':') {
                    current_header_.name.end = pos_;

                    header_state_ =
                        HeaderState::SpacesBeforeValue;

                    ++pos_;
                    break;
                }

                if (!is_header_name_char(ch)) {
                    return error();
                }

                consume_header_name_char(ch);

                ++pos_;
                break;

            // ----------------------------------------------------
            // Host:     example.com
            //           ^
            // ----------------------------------------------------
            case HeaderState::SpacesBeforeValue:
                if (ch == ' ' || ch == '\t') {
                    ++pos_;
                    break;
                }

                if (ch == '\r') {
                    current_header_.value.begin = pos_;
                    current_header_.value.end = pos_;

                    header_state_ =
                        HeaderState::AlmostDone;

                    ++pos_;
                    break;
                }

                if (ch == '\n') {
                    current_header_.value.begin = pos_;
                    current_header_.value.end = pos_;

                    ++pos_;

                    return header_done();
                }

                if (ch == '\0') {
                    return error();
                }

                current_header_.value.begin = pos_;

                header_state_ =
                    HeaderState::Value;

                ++pos_;
                break;

            // ----------------------------------------------------
            // Host: example.com
            //       ^^^^^^^^^^^
            // ----------------------------------------------------
            case HeaderState::Value:
                if (ch == '\r') {
                    current_header_.value.end = pos_;

                    header_state_ =
                        HeaderState::AlmostDone;

                    ++pos_;
                    break;
                }

                if (ch == '\n') {
                    current_header_.value.end = pos_;

                    ++pos_;

                    return header_done();
                }

                if (ch == ' ' || ch == '\t') {
                    // 先记录潜在结束位置。
                    trailing_space_pos_ = pos_;

                    header_state_ =
                        HeaderState::SpacesAfterValue;

                    ++pos_;
                    break;
                }

                if (ch == '\0') {
                    return error();
                }

                ++pos_;
                break;

            // ----------------------------------------------------
            // Value 后面的空格。
            //
            // Header: value      \r\n
            //
            // 我们希望 value 不包含尾部空格。
            // ----------------------------------------------------
            case HeaderState::SpacesAfterValue:
                if (ch == ' ' || ch == '\t') {
                    ++pos_;
                    break;
                }

                if (ch == '\r') {
                    current_header_.value.end =
                        trailing_space_pos_;

                    header_state_ =
                        HeaderState::AlmostDone;

                    ++pos_;
                    break;
                }

                if (ch == '\n') {
                    current_header_.value.end =
                        trailing_space_pos_;

                    ++pos_;

                    return header_done();
                }

                if (ch == '\0') {
                    return error();
                }

                // 空格只是 value 中间的一部分。
                header_state_ = HeaderState::Value;

                ++pos_;
                break;

            case HeaderState::AlmostDone:
                if (ch != '\n') {
                    return error();
                }

                ++pos_;

                return header_done();

            case HeaderState::HeadersAlmostDone:
                if (ch != '\n') {
                    return error();
                }

                ++pos_;

                header_state_ =
                    HeaderState::Start;

                return {
                    .status = Status::HeadersDone,
                    .consumed = pos_
                };
            }
        }

        return need_more();
    }

private:
    // ============================================================
    // Header name:
    //
    // validate + lowercase + hash
    // 一次完成
    // ============================================================

    void consume_header_name_char(unsigned char ch) {
        const unsigned char lower = ascii_lower(ch);

        current_header_.hash =
            current_header_.hash * 31 + lower;

        if (current_header_.lowercase_length <
            current_header_.lowercase_name.size()) {

            current_header_.lowercase_name[
                current_header_.lowercase_length
            ] = static_cast<char>(lower);
        }

        ++current_header_.lowercase_length;
    }

    static unsigned char ascii_lower(unsigned char ch) noexcept {
        if (ch >= 'A' && ch <= 'Z') {
            return ch | 0x20;
        }

        return ch;
    }

private:
    // ============================================================
    // URI bitmap
    //
    // 这里没有直接复制 nginx 表，
    // 而是自己构造一个教学版 bitmap。
    // ============================================================

    static bool is_usual(unsigned char ch) noexcept {
        // 对正常 URI 最常见的字符走 fast path。
        //
        // a-z A-Z 0-9
        // - _ ~
        //
        // slash / 故意排除，因为它参与状态转换。
        if (ch >= 'a' && ch <= 'z') {
            return true;
        }

        if (ch >= 'A' && ch <= 'Z') {
            return true;
        }

        if (ch >= '0' && ch <= '9') {
            return true;
        }

        switch (ch) {
        case '-':
        case '_':
        case '~':
        case ':':
        case '@':
        case '&':
        case '=':
        case '+':
        case ',':
            return true;

        default:
            return false;
        }
    }

    static bool is_control(unsigned char ch) noexcept {
        return ch < 0x20 || ch == 0x7f;
    }

    static bool is_method_char(unsigned char ch) noexcept {
        return
            (ch >= 'A' && ch <= 'Z') ||
            ch == '-' ||
            ch == '_';
    }

    static bool is_header_name_char(
        unsigned char ch
    ) noexcept {
        // RFC token 的简化实现。
        if (ch >= 'a' && ch <= 'z') {
            return true;
        }

        if (ch >= 'A' && ch <= 'Z') {
            return true;
        }

        if (ch >= '0' && ch <= '9') {
            return true;
        }

        switch (ch) {
        case '!':
        case '#':
        case '$':
        case '%':
        case '&':
        case '\'':
        case '*':
        case '+':
        case '-':
        case '.':
        case '^':
        case '_':
        case '`':
        case '|':
        case '~':
            return true;

        default:
            return false;
        }
    }

private:
    void parse_method(std::string_view buffer) {
        const auto method =
            method_slice_.view(buffer);

        if (method == "GET") {
            method_type_ = Method::Get;
        } else if (method == "POST") {
            method_type_ = Method::Post;
        } else if (method == "PUT") {
            method_type_ = Method::Put;
        } else if (method == "DELETE") {
            method_type_ = Method::Delete;
        } else if (method == "HEAD") {
            method_type_ = Method::Head;
        } else if (method == "OPTIONS") {
            method_type_ = Method::Options;
        } else if (method == "PATCH") {
            method_type_ = Method::Patch;
        } else {
            method_type_ = Method::Unknown;
        }
    }

    void reset_current_header() {
        current_header_ = Header{};
        trailing_space_pos_ = 0;
    }

    Result header_done() {
        header_state_ = HeaderState::Start;

        return {
            .status = Status::HeaderDone,
            .consumed = pos_
        };
    }

    Result need_more() const noexcept {
        return {
            .status = Status::NeedMore,
            .consumed = pos_
        };
    }

    Result error() const noexcept {
        return {
            .status = Status::Error,
            .consumed = pos_
        };
    }

private:
    // ============================================================
    // parser state
    // ============================================================

    std::size_t pos_ = 0;

    bool request_line_done_ = false;

    RequestState request_state_ =
        RequestState::Start;

    HeaderState header_state_ =
        HeaderState::Start;

    // HTTP
    int http_major_ = 0;
    int http_minor_ = 0;

    Method method_type_ = Method::Unknown;
    Slice method_slice_;

    Slice uri_;
    Slice args_;

    bool complex_uri_ = false;
    bool quoted_uri_ = false;

    Header current_header_;

    std::size_t trailing_space_pos_ = 0;
};