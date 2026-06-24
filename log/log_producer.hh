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
    SpscByteQueue<M_SPSCSIZE>* q = GlogalQueue<M_SPSCSIZE>::instance()->register_buffer();
    ~LoggerProducer() {
       // FIXME: 第一版没有对q进行删除 而且 线程退出 会丢部分没同步日志！！！
    }
};

inline thread_local LoggerProducer producer;

