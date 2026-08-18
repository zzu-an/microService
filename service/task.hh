#pragma once
#include <cassert>
#include <cstdint>
#include <queue>
#include <stdexcept>
#include <string>
#include <vector>

// 单次请求的上下文
struct RequestContext {
    std::uint64_t thread_id_{};
    int notify_fd_ {-1};
    std::string service_name{};

    std::string Tostring() const {
        return std::string("") + std::to_string(thread_id_)+ " " + std::to_string(notify_fd_) + " " + service_name +  " ";
    }
};




