/************************************************************************
 * 文件名：SpscByteQueue.hh
 * 
 * 描述：这个是专门针对日志系统做的优化队列
 1. 缓存读写指针 减少原子同步次数
 2. 批量读取/写入（通过预留实现）
 3. 生产指针 - 消费指针 > 64   这个不需要了 坑人的一批！！！！
 4. N必须是2^n
 5. 不足一条消息 填充padding 直接换行  这个没处理好 前期浪费不少时间 导致读取不线性
 6. 防止伪共享
 7. 多申请内存 保证换行存在
 * 接口：
 *   - None
 ************************************************************************/
#pragma once
#include <atomic>
#include <cassert>
#include <cstring>

#include "log_single_thread.h"

enum HeaderType : uint8_t {
    data=0,
    padding // padding目前就是换行用的
};

struct Header {
    HeaderType header_type;
    size_t msg_length;
};





template<size_t N>
class SpscByteQueue {
public:
    // 之前的逻辑有问题 对于插入失败的情况 不能正常回退
    char* apply_write(size_t len) {

        // 用于回退使用
        auto write_cursor = write_t;

        // 首先判断是否换行
        if (write_t + len + GUARD + 1 >= capacity) {
            buffer[write_t] = 255;
            write_t = 0;
        }

        // 不同步
        if (read_t >write_t + len + GUARD || read_t < write_t) {
            // 够写
            reserve_t = len + GUARD;
            return ptr(write_t);
        }

        // 同步
        read_t = read_pos.load(std::memory_order::acquire);
        if (read_t >write_t + len + GUARD || read_t < write_t) {
            // 够写
            reserve_t = len + GUARD;
            return ptr(write_t);
        }else {
            // 日志真的满了
            buffer[write_t] = 0; // 换行一定失败
            write_t = write_cursor; // 重置write_t
            reserve_t = 0;
            return nullptr;
        }
    }

    /// 同步
    void commit_write() {
        write_t += reserve_t;
        LOG<<"当前提交，"<<write_t <<"   ====   "<<capacity;
        write_pos.store(write_t,std::memory_order::release);
    }

    void apply_read(size_t &read_pos_,size_t &write_pos_) const {
        read_pos_ = read_pos.load(std::memory_order::relaxed);
        write_pos_ = write_pos.load(std::memory_order_acquire);
    }

    void commit_read(const size_t read_) {
        read_pos.store(read_,std::memory_order_relaxed);
    }


    char* ptr(size_t pos) {
        return buffer+pos;
    }





    static constexpr size_t GUARD = 64;

    alignas(64) std::atomic<size_t> write_pos{GUARD};
    alignas(64) std::atomic<size_t> read_pos{0};
    size_t read_t{0};
    size_t write_t{GUARD};
    size_t reserve_t{0};
    size_t capacity = 1 << N;
    char* buffer = new char[1 << N];
};


# define M 8

template<size_t N=M>
class GlogalQueue {
public:
    static SpscByteQueue<N>* register_buffer() {
        auto* t = new SpscByteQueue<N>();
        log_queue.push_back(t);
        return t;
    }

    static GlogalQueue& instance() {
        static GlogalQueue q;
        return q;
    }

public:
    inline static std::vector<SpscByteQueue<N>*> log_queue;
};
