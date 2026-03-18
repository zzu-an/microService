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
static std::ofstream log_file("/tmp/debug.log", std::ios::app);

class LoggerConsumer {
public:
    LoggerConsumer() = default;

    static size_t pop(SpscByteQueue<M>* q) {
        size_t read_pos;
        size_t write_pos;
        size_t count{0};
        q->apply_read(read_pos,write_pos);
        LOG<< "读写指针" << read_pos<<" " << write_pos;

        while (true) {
            auto t_ = read_pos;
            read_pos += q->GUARD;

            if (*(q->ptr(read_pos))==255) {
                LOG<< "需要换行";
                read_pos = 0;
            }

            if (read_pos==write_pos) {
                // 没数据可读
                LOG<< "无数据可读";
                read_pos = t_;
                break;
            }

            int value;

            std::memcpy(&value, q->ptr(read_pos), sizeof(int));
            consume_log(q->ptr(read_pos),value);
            read_pos += value;
            read_pos += q->GUARD;
            count += value;
            LOG<< "数据长度为" << value << "读指针:" <<read_pos ;
        }

        q->commit_read(read_pos);
        return count;
    }

    static void consume_log(const char* ptr,size_t len) {
        for (int i=0;i<len;i++) {
            std::cout<< int(ptr[i]) <<" ";
        }
        std::cout<<"\n";
    }

    // static void consume_log(const char* ptr,size_t len) {
    //
    //     static int line_count = 0;
    //
    //     if (line_count >= 4000) {
    //         return;
    //     }
    //
    //     for (int i=0;i<len;i++) {
    //         log_file << int(ptr[i]) <<" ";
    //     }
    //     log_file << "\n";
    //     log_file.flush();
    //     line_count++;
    // }
    // 执行环节

};
