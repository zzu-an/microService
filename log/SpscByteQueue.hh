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

enum class HeaderType : uint8_t {
    data=0,
    padding=1 // padding目前就是换行用的
};

struct Header {
    uint32_t header_type:1;
    uint32_t length:31;

    Header()=default;
    Header(HeaderType type,size_t len) {
        header_type = static_cast<uint32_t>(type);
        length = len & 0x7FFFFFFF;
    }

    Header(HeaderType type,uint32_t len) {
        header_type = static_cast<uint32_t>(type);
        length = len & 0x7FFFFFFF;
    }

    Header(uint32_t raw) {
        header_type = (raw >> 31) & 1;
        length = raw & 0x7FFFFFFF;
    }

    [[nodiscard]] uint32_t toRaw() const {
        return (header_type << 31) | length;
    }


    HeaderType getType() const {
        return static_cast<HeaderType>(header_type);
    }

    uint32_t getLength() const {
        return length;
    }

};

# define M 8

template<size_t N=M>
class SpscByteQueue {
public:
    struct  Meta {

        Meta(char *st, char *cur, size_t len)
            : st(st),
              cur(cur),
              len(static_cast<uint32_t>(len)) {
        }

        Meta()=default;

        char* data(){return cur;}
        uint32_t size(){return len;}
    private:
        char* st;
        char* cur;
        uint32_t len;
        friend class SpscByteQueue;
    };

    // 这里会申请出内存
    // 不要把 状态判断 与 逻辑流程 混合在一起

    enum class WriteState {
        OK,         // 可以直接写
        NEED_WRAP,  // 需要换行
        NO_SPACE    // 完全不够
    };

    WriteState check_space(size_t write_t,
        size_t read_cache,
        size_t need,   // len + HEADER_SIZE
        size_t capacity
    ){
        if (write_t + need > capacity) {

        }
    }

    Meta apply_write(uint32_t len) {
        bool upt_flag = false;
        while (true) {
            if (write_t + len + HEADER_SIZE>capacity) { // 可以等于
                // 换行
                if (write_t >= read_cache && len + HEADER_SIZE < read_cache) {
                    // 有效换行
                    auto header = Header(HeaderType::padding,0u);
                    memcpy(ptr(write_t),&header,HEADER_SIZE);// 不用担心不够储存
                    LOG<<"换行" << write_t << " " <<len << " " <<HEADER_SIZE << " " <<capacity;
                    write_t = 0;
                    continue;
                }
            }else {

                if (write_t>=read_cache || write_t + len + HEADER_SIZE < read_cache) {
                    // 不用换行 而且 读写间距正常
                    write_t += len+HEADER_SIZE;
                    auto meta = Meta{ptr(write_t),ptr(write_t),len+HEADER_SIZE};
                    auto header = Header(HeaderType::data,len+HEADER_SIZE);
                    append(meta,&header,HEADER_SIZE);
                    LOG<<"新增成功";
                    return meta;
                }
                // 不用换行 但是 读写间距不够
                if (!upt_flag) {
                    // 看看是不是read没有更新导致的
                    read_cache = read_pos.load(std::memory_order::relaxed);
                    upt_flag = true;
                    LOG<<"更新read" << read_cache;
                    continue;
                }
            }
            // read更新也不够
            LOG<<"不够 太不够了";
            return Meta{nullptr,nullptr,0};
        }
    }

    static void append(Meta& msg,const void* data,size_t len) {
        if (msg.len>len) {
            memcpy(msg.cur,data,len);
            msg.cur +=len;
            msg.len-=len;
        }else {
            memcpy(msg.cur,data,msg.len);
            msg.cur +=msg.len;
            msg.len = 0;
        }
    };

    void commit_write() {
        write_pos.store(write_t,std::memory_order_release);
    }

    void apply_read() {
        write_t = write_pos.load(std::memory_order::acquire);
    }

    Meta next_msg() {
        Header header{};

        while (true) {
            memcpy(&header,ptr(read_t),HEADER_SIZE);
            // 先检查是否padding
            if (header.getType() == HeaderType::padding) {
                read_t = 0;
                continue;
            }

            // 前进
            if (read_t != write_t) {
                auto res = Meta{ptr(read_t),ptr(read_t+HEADER_SIZE),header.getLength()-HEADER_SIZE};
                read_t += header.getLength();
                return res;
            }

            return Meta{nullptr,nullptr,0u};
        }

    }

    void commit_read() {
        read_pos.store(read_t,std::memory_order_relaxed);
    }


    char* ptr(size_t len) {
        return buffer+len;
    }

    static constexpr size_t HEADER_SIZE = sizeof(Header);

    size_t read_t; // 读者 批量处理用的
    // 原子变量的缓存 生产者用，消费者不能用
    size_t write_t{0};
    size_t read_cache{0};
    // read==write 说明读完了，全可写
    alignas(64) std::atomic<size_t> write_pos{0};  // 当前该读哪里了
    alignas(64) std::atomic<size_t> read_pos{0};   // 当前该写哪里了
    static constexpr size_t capacity = 1 << N;
    char* buffer = new char[capacity + 100]; // 预留空间存临界哨兵
};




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
