/************************************************************************
 * 文件名：log_consumer.hh
 * 
 * 描述：
 *   - None 
 * 接口：
 *   - None
 ************************************************************************/
#pragma once
#include <iostream>
#include <vector>
#include "SpscByteQueue.hh"
#include "log_single_thread.h"

#include <iostream>
#include <vector>
#include <fstream>
#include "byteSerialize.hh"

#include <fstream>



class LoggerConsumer {
public:
    LoggerConsumer() = default;

    template <typename F>
    static void pop(SpscByteQueue<>* q, F&& f) {
        q->apply_read();
        while (true) {
            auto msg = q->next_msg();
            auto ptr = msg.data();
            if (!ptr)break;
            auto len = msg.size();
            f(ptr,len);
        }
        q->commit_read();
    }

    static void append_log(const char* ptr, uint32_t len, std::string& output) {
        ByteMeta meta(const_cast<char*>(ptr),const_cast<char*>(ptr),len);
        auto buf = Serializer::deserialize(meta);
        output.append(buf.data(), buf.size());
        output.push_back('\n');
    }

    static void consume_log(const char* ptr,uint32_t len) {
        std::string output;
        append_log(ptr, len, output);
        std::cout.write(output.data(), static_cast<std::streamsize>(output.size()));
    }
};
