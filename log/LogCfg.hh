/************************************************************************
 * 文件名：LogCfg.hh
 * 
 * 描述：
 *   - None 
 * 接口：
 *   - None
 ************************************************************************/
#pragma once
#include "timer/time_util.hh"
#include "util/thread_impl.hh"
#include <cstring>

enum LogLevel {
    TRACE=0,// 打印变量 print场景
    DEBUG=1,// 跟踪状态 一些状态 执行情况
    INFO=2,// 重要信息 关键业务强调+业务信息
    WARN=3,// 潜在问题 配置问题,可恢复
    ERROR=4,// 功能失败 数据库连接失败
    FATAL=5,// 致命问题 内存耗尽
};

inline int LogLevel_convert_int(LogLevel l) {
    return static_cast<int>(l);
}

inline uint64_t get_thread_id() {
    return __thread_id__;
}










struct format_prefix {
    int level_log;
    size_t now;
    uint64_t thread_id;
    uint32_t line;
    std::string_view file_name{};
    std::string_view func_name{};
};