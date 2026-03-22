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
#include <functional>
#include "byteSerialize.hh"

#include <fstream>



class LoggerConsumer {
public:
    LoggerConsumer() = default;

    static void pop(SpscByteQueue<>* q,std::function<void(const char*,uint32_t)>f) {
        q->apply_read();
        int count = 0;
        while (true) {
            auto msg = q->next_msg();
            auto ptr = msg.data();
            if (!ptr)break;
            auto len = msg.size();
            f(ptr,len);
        }
        q->commit_read();
    }

    static void consume_log(const char* ptr,uint32_t len) {
        int i = 0;
        ByteMeta meta(const_cast<char*>(ptr),const_cast<char*>(ptr),len);
        auto buf = Serializer::deserialize(meta);
        std::cout<<std::string(buf.data(),buf.size())<<"\n";
    }
};
