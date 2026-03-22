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
        // std::cout<<"apply_read" <<std::endl;
        int count = 0;
        while (true) {
            auto msg = q->next_msg();
            auto ptr = msg.data();
            // LOG<< "count:" <<count++;
            // if (count++>10) {
            //     break;
            // }
            if (!ptr)break;
            auto len = msg.size();
            f(ptr,len);
        }
        // std::cout<<"commit_read" <<std::endl;
        q->commit_read();
    }

    static void consume_log(const char* ptr,uint32_t len) {
        int i = 0;

        // while (i<len) {
        //     std::cout<< int(ptr[i++]) <<" ";
        // }
        // std::cout<<""<<std::endl;

        ByteMeta meta(const_cast<char*>(ptr),const_cast<char*>(ptr),len);
        auto buf = Serializer::deserialize(meta);
        LOG<<std::string(buf.data(),buf.size())<<std::endl;
    }
};
