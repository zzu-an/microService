/************************************************************************
 * 文件名：log_producer.hh
 * 
 * 描述：
 *   - None 
 * 接口：
 *   - None
 ************************************************************************/
#pragma once
/*
 * 线程本地buffer：单生产 单消费
 *
 */
#include "SpscByteQueue.hh"


class LoggerProducer {
public:
    LoggerProducer() = default;
    SpscByteQueue<M_SPSCSIZE>* q = GlogalQueue<M_SPSCSIZE>::instance().register_buffer();
    ~LoggerProducer() {
        std::cout<<"发生了析构"<<std::endl;
        std::lock_guard lck(GlogalQueue<M_SPSCSIZE>::mtx);
        auto global_queue = GlogalQueue<M_SPSCSIZE>::log_queue;
        auto it = global_queue.begin();
        while (it != global_queue.end()) {
            if (*it == q) {
                *it = nullptr;
            }
        }
    }
};

inline thread_local LoggerProducer producer;

