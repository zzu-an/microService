#pragma once
#include <cassert>
#include <cstdint>
#include <queue>
#include <stdexcept>
#include <string>
#include <vector>

// 单次请求的上下文
struct RequestContext {
    std::uint64_t thread_id_;
    int notify_fd_ {-1};
    std::string service_name;
};




