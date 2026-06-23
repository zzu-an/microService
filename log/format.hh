/************************************************************************
 * 文件名：format.h
 * 描述：
 *
 * 接口：
 *   - None
 ************************************************************************/
#pragma once

#include <fmt/base.h>
#include <fmt/chrono.h>
#include <fmt/format.h>
#include <fmt/ranges.h>
#include "fmt/args.h"
#include "LogCfg.hh"
/*
| 标记           | 作用           |
| ------------ | ------------ |
| `<`          | 左对齐          |
| `>`          | 右对齐          |
| `^`          | 居中对齐         |
| `width`      | 最小宽度，不够用空格填充 |
| `.precision` | 最大字符数（字符串截断） |
*/


// 封装常用fmt格式化函数
#include "log/argtype.hh"

// fmt 格式化支持 Arg 结构体
#include <fmt/format.h>

// Arg 的 fmt::formatter 特化
namespace fmt {

template<>
struct formatter<Arg> {
    constexpr auto parse(format_parse_context& ctx) { return ctx.begin(); }
    template <typename FormatContext>
    auto format(const Arg& a, FormatContext& ctx)const {
        switch (a.type) {
            case ArgType::INT:
                return format_to(ctx.out(), "{}", a.i);
            case ArgType::SIZE_T:
                return format_to(ctx.out(), "{}", a.u);
            case ArgType::DOUBLE:
                return format_to(ctx.out(), "{}", a.d);
            case ArgType::STRING_VIEW:
                return format_to(ctx.out(), "{}", std::string_view(a.str.data, a.str.len));
            default:
                return format_to(ctx.out(), "<Unknown Arg>");
        }
    }
};

template<>
struct formatter<format_prefix> {
    constexpr auto parse(format_parse_context& ctx) { return ctx.begin(); }
    template <typename FormatContext>
    auto format(const format_prefix& p, FormatContext& ctx) const{
        // 时间格式化
        char now[32];
        HighPerfClock::format_now(now);
        // return format_to(ctx.out(), "[{}][{}][{}:{}][{}]", buf, p.thread_id, p.file_name, p.line, p.func_name);
        return format_to(ctx.out(), "[{}][{}][t_id={}][ {}:{} {}] ", now,int_convert_LogLevel(p.level_log), p.thread_id,p.file_name,p.line,p.func_name);
    }
};

}


struct FormatMeta {
    std::string first{};
    std::vector<ArgType> second{};

    FormatMeta() : first(), second() {}

    FormatMeta(const std::string &first, const std::vector<ArgType> &second)
        : first(first),
          second(second) {
    }
    // 判断主键是否相同
    bool operator==(const FormatMeta &other) const {

        if (other.second.size() != second.size() || first != other.first) {
            return false;
        }
        for (int i=second.size()-1;i>=0;i--) {
            if (other.second[i]!=second[i]) {
                return false;
            }
        }
        return true;
    }

    static size_t hash_vec(const std::vector<ArgType>& vec) {
        size_t hash = 0;
        for (ArgType v:vec) {
            hash ^= static_cast<size_t>(v);
            hash *= 0x9e370001;
        }
        return hash;
    }
    // hash函数
    size_t operator()(const FormatMeta& key) const {
        auto key1 = std::hash<std::string>{}(first);
        auto key2 = hash_vec(second);

        return key1 ^(key2 << 1);
    }

    [[nodiscard]] std::string to_string() const {
        std::string res = "{";
        for (const auto v:second) {
            res += std::string(argTypeToString(v)) + ",";
        }
        res +="}";
        return "Meta{" + first +","+res +"}";
    }
};

class LogFormat {
    inline static int count = 0;
    inline static std::mutex mtx{};
    inline static std::unordered_map<FormatMeta,int,FormatMeta> q{};// 防止重复注册

public:
    inline static std::vector<FormatMeta> vec_format{};// 元数据
    static LogFormat* instance() {
        static LogFormat fmt_{};
        return &fmt_;
    }

    template<typename ... Args>
    static size_t get_format_id(const char* fmt,Args... args) {
        FormatMeta t;
        t.first = fmt;
        if constexpr (sizeof...(args) > 0) {
            t.second = {make_arg(args).type...};
        }
        std::lock_guard lck(mtx);

        if (!q.contains(t)) {
            // 新的类型
            q[t] = count++;
            vec_format.push_back({std::string(fmt),t.second});
        }
        return q[t];
    }
    template<typename ... Args>
    static std::vector<Arg> write_args(Args... args) {
        return {make_arg(args)...};
    }

};



