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
#include <vector>
#include "log_single_thread.h"


enum class HeaderType : uint8_t {
    data=0,
    padding=1 // padding目前就是换行用的
};

struct Header {
private:
    uint32_t raw_{0};

    static constexpr uint32_t TYPE_SHIFT = 31;
    static constexpr uint32_t TYPE_MASK  = 0x80000000;
    static constexpr uint32_t LEN_MASK   = 0x7FFFFFFF;

public:
    Header() = default;

    Header(HeaderType type, uint32_t len) {
        set(type, len);
    }

    explicit Header(uint32_t raw) : raw_(raw) {}

    // ======================
    // 核心接口
    // ======================

    void set(HeaderType type, uint32_t len) {
        raw_ = (static_cast<uint32_t>(type) << TYPE_SHIFT)
             | (len & LEN_MASK);
    }

    [[nodiscard]] uint32_t toRaw() const {
        return raw_;
    }

    [[nodiscard]] HeaderType getType() const {
        return static_cast<HeaderType>((raw_ & TYPE_MASK) >> TYPE_SHIFT);
    }

    [[nodiscard]] uint32_t getLength() const {
        return raw_ & LEN_MASK;
    }

    // ======================
    // 便捷接口（推荐加）
    // ======================

    [[nodiscard]] bool isPadding() const {
        return getType() == HeaderType::padding;
    }

    [[nodiscard]] bool isData() const {
        return getType() == HeaderType::data;
    }

    // ======================
    // 静态工具函数（很实用）
    // ======================

    static uint32_t encode(HeaderType type, uint32_t len) {
        return (static_cast<uint32_t>(type) << TYPE_SHIFT)
             | (len & LEN_MASK);
    }

    static Header decode(uint32_t raw) {
        return Header(raw);
    }
};

# define M_SPSCSIZE 16

template<size_t N=M_SPSCSIZE>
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
    uint64_t thread_id = __thread_id__;
    // 这里会申请出内存
    // 不要把 状态判断 与 逻辑流程 混合在一起

    enum class WriteState {
        OK,         // 可以直接写
        NEED_WRAP,  // 需要换行
        NO_SPACE    // 完全不够
    };

    std::string to_str_state(WriteState s) {
        if (s == WriteState::OK)return "OK";
        if (s == WriteState::NEED_WRAP) return "WRAP";
        return "NO_SPACE";
    }

    WriteState check_space(size_t write_cursor,
        size_t read_cursor,
        size_t need,   // len + HEADER_SIZE
        size_t cap
    ){
        if (write_cursor + need <= cap) {
            // 不用换行
            if (write_cursor >= read_cursor || write_cursor + need < read_cursor) {
                // 写指针在前面或者是 写指针不会超过读指针
                return WriteState::OK;
            }
        }else {
            // 换行
            if (write_cursor >= read_cursor && need < read_cursor) {
                // 写指针 本来
                return WriteState::NEED_WRAP;
            }
        }
        return WriteState::NO_SPACE;
    }

    Meta apply_write(uint32_t len) {
        bool upt_flag = false;
        size_t need = len + HEADER_SIZE;
        while (true) {
            auto state = check_space(write_t, read_cache, need, capacity);
            // LOG << "state:" << to_str_state(state) <<" " << write_t <<" " << read_cache;
            if (state == WriteState::OK) {

                auto meta = Meta{ptr(write_t), ptr(write_t), need};
                Header header(HeaderType::data, need);

                append(meta, &header, HEADER_SIZE);
                write_t += need;
                return meta;
            }

            if (state == WriteState::NEED_WRAP) {

                Header header(HeaderType::padding, 0u);
                memcpy(ptr(write_t), &header, HEADER_SIZE);
                write_t = 0;
                continue;
            }

            // NOTE:不丢日志 阻塞写入
            read_cache = read_pos.load(std::memory_order::relaxed);
            continue;

            // TODO:阻塞退避算法
            // NOTE:丢日志做法
            if (!upt_flag) {
                read_cache = read_pos.load(std::memory_order::relaxed);
                upt_flag = true;
                continue;
            }
            // LOG<<"NO_SPACE";
            // exit(-1);
            return Meta{nullptr, nullptr, 0};
        }
    }

    static void append(Meta& msg,const void* data,size_t len) {

        if (msg.len>=len) {
            memcpy(msg.cur,data,len);
            msg.cur +=len;
            msg.len-=len;

        }else {
            assert(false && "内存计算有问题");
            memcpy(msg.cur,data,msg.len);
            msg.cur +=msg.len;
            msg.len = 0;
        }
    };

    static const char* remove(Meta& msg,size_t len) {
        auto* ptr = msg.data();
        // std::cout<<msg.len <<"==="<<len <<std::endl;
        if (msg.len>=len) {
            msg.cur += len;
            msg.len -= len;
            return ptr;
        }else {
            throw std::runtime_error(std::to_string(msg.len) + " " +std::to_string(len) +  "内存计算有问题");
            return nullptr;
        }
    }

    void commit_write() {
        write_pos.store(write_t,std::memory_order_release);
    }

    void apply_read() {

        assert(guard == 0xDEADBEEFCAFEBABE);
        write_cache = write_pos.load(std::memory_order::acquire);
    }

    Meta next_msg() {
        Header header{};

        while (true) {

            // 先判断当前是否追上 然后再判断是不是数据Header
            if (read_t != write_cache) {
                memcpy(&header,ptr(read_t),HEADER_SIZE);
                // LOG<< read_t <<" " << write_cache <<" " << (header.isPadding()?"padding":"data");
                // 先检查是否padding
                if (header.getType() == HeaderType::padding) {
                    read_t = 0;
                    continue;
                }
                assert(header.getLength() >= HEADER_SIZE);
                auto res = Meta{ptr(read_t),ptr(read_t+HEADER_SIZE),header.getLength()-HEADER_SIZE};
                read_t += header.getLength();
                return res;
            }else {
                // LOG<< read_t <<" " << write_cache << " no_data...";
                return Meta{nullptr,nullptr,0u};
            }


        }

    }





    void commit_read() {
        read_pos.store(read_t,std::memory_order_relaxed);
    }


    char* ptr(size_t len) {
        return buffer+len;
    }

    static constexpr size_t HEADER_SIZE = sizeof(Header);

    size_t read_t{0}; // 读者 批量处理用的
    size_t write_cache{0};
    // 原子变量的缓存 生产者用，消费者不能用
    size_t write_t{0};
    size_t read_cache{0};
    // read==write 说明读完了，全可写
    uint64_t guard = 0xDEADBEEFCAFEBABE;
    alignas(64) std::atomic<size_t> write_pos{0};  // 当前该读哪里了
    alignas(64) std::atomic<size_t> read_pos{0};   // 当前该写哪里了
    static constexpr size_t capacity = 1 << N;
    char* buffer = new char[capacity + 100]; // 预留空间存临界哨兵
};




template<size_t N=M_SPSCSIZE>
class GlogalQueue {
public:
    static SpscByteQueue<N>* register_buffer() {
        auto* t = new SpscByteQueue<N>();
        {
            std::lock_guard lck(mtx);
            log_queue.push_back(t);
        }
        // 防止指令前移
        _new_thread_flag.store(true,std::memory_order::release);
        return t;
    }

    static GlogalQueue* sync_queue() {
        std::lock_guard lck(mtx);
        _new_thread_flag.store(false,std::memory_order::relaxed);
        return instance();
    }

    static GlogalQueue* instance() {
        static auto* q = new GlogalQueue();
        return q;
    }

public:
    inline static std::mutex mtx;
    inline static std::atomic<bool> _new_thread_flag{false};
    inline static std::vector<SpscByteQueue<N>*> log_queue;
};
