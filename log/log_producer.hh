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

    char* push(size_t len) {
        return q->apply_write(len);
    }
    void commit() {
        q->commit_write();
    }

    SpscByteQueue<M>* q = GlogalQueue<M>::instance().register_buffer();
};

inline thread_local LoggerProducer producer;



