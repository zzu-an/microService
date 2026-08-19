/************************************************************************
 * 文件名：atomTest.hh
 * 
 * 描述：
 *   - None 
 * 接口：
 *   - None
 ************************************************************************/
#pragma once
#include <random>

#include "atomBase.hh"
#include "log/log_interface.hh"
#include "service/task.hh"
#include "pool/memory/slice.hh"
#include "timer/timer_util.hh"


class atomTest:public AtomBase<atomTest> {
public:
    REG("/ping")
    Lazy<int> test_user(RequestContext& task_context,mem::Slice&& slice) {
        const char* str =reinterpret_cast<const char*>(slice.data());
        std::string_view s(str, slice.length());
        LOG_DEBUG("当前的slice:{},task_context: {}",s,task_context.Tostring());

        // static thread_local std::mt19937 rng(std::random_device{}());
        // std::uniform_int_distribution<uint64_t> dist(50, 100);
        // co_await Sleep(200);

        co_return 41;
    };

    void init() {
        printf("当前atomTest类的初始化...");
    }

private:
    const char* __prefix = "/test";
};

