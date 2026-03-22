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
        TimeFmt t = GetCurrentTimeFmt(static_cast<std::time_t>(p.now));
        char buf[20];
        snprintf(buf, sizeof(buf), "%02d-%02d-%02d %02d:%02d:%02d",
            t.year % 100, t.month, t.day, t.hour, t.minute, t.second);
        // return format_to(ctx.out(), "[{}][{}][{}:{}][{}]", buf, p.thread_id, p.file_name, p.line, p.func_name);
        return format_to(ctx.out(), "[{}]",  p.thread_id);
    }
};

}


