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


/// NOTE: string返回的是字节长度
/// NOTE: padding在插入时不会被及时回收 导致换行之后的最大长度不是容量的长度 然后死锁（正在插入的padding无法被消费者释放）  改进  减小最大长度为容量的一般 避免了很多问题
enum class OversizePolicy {
    Truncate,   // 截断 会出问题！！！！
    Drop,       // 返回 nullptr
};

struct Backoff {
    uint32_t count{0};

    void pause() {
        if (count < 64) {
#if defined(__x86_64__) || defined(__i386__)
            __builtin_ia32_pause();
#else
            std::atomic_signal_fence(std::memory_order_seq_cst);
#endif
        } else if (count < 128) {
            std::this_thread::yield();
        } else {
            std::this_thread::sleep_for(std::chrono::microseconds(1));
        }

        if (count < 10000) {
            ++count;
        }
    }

    void reset() {
        count = 0;
    }
};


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

template<size_t N = M_SPSCSIZE,
         OversizePolicy OVERSIZE_POLICY = OversizePolicy::Drop>
class SpscByteQueue {
public:
    static constexpr size_t HEADER_SIZE = sizeof(Header);
    static constexpr size_t capacity = 1ULL << N;
    static constexpr size_t mask = capacity - 1;

    struct Meta {
        Meta(char* st, char* cur, size_t len)
            : st(st), cur(cur), len(static_cast<uint32_t>(len)) {}

        Meta() = default;

        char* data() { return cur; }
        uint32_t size() const { return len; }
        explicit operator bool() const { return cur != nullptr && len > 0; }

    private:
        char* st{nullptr};
        char* cur{nullptr};
        uint32_t len{0};

        friend class SpscByteQueue;
    };

    enum class WriteState {
        OK,
        NEED_WRAP,
        NO_SPACE
    };

    SpscByteQueue()
        : buffer(new char[capacity + HEADER_SIZE]) {
        static_assert((capacity & (capacity - 1)) == 0,
                      "capacity must be power of two");
    }

    ~SpscByteQueue() {
        delete[] buffer;
    }

    SpscByteQueue(const SpscByteQueue&) = delete;
    SpscByteQueue& operator=(const SpscByteQueue&) = delete;
    SpscByteQueue(SpscByteQueue&&) = delete;
    SpscByteQueue& operator=(SpscByteQueue&&) = delete;

    WriteState check_space(size_t write_cursor,
                           size_t read_cursor,
                           size_t need) const {
        if (need >= capacity) {
            return WriteState::NO_SPACE;
        }

        size_t used = write_cursor - read_cursor;
        size_t free_space = capacity - used;

        // 保留至少 1 字节，避免满/空边界问题
        if (free_space <= need) {
            return WriteState::NO_SPACE;
        }

        size_t write_off = write_cursor & mask;
        size_t tail_space = capacity - write_off;

        if (need <= tail_space) {
            return WriteState::OK;
        }

        return WriteState::NEED_WRAP;
    }

    Meta apply_write(uint32_t& len) {
        static constexpr size_t MAX_PAYLOAD_SIZE = capacity/2 - HEADER_SIZE - 1;

        if constexpr (OVERSIZE_POLICY == OversizePolicy::Truncate) {
            if (len > MAX_PAYLOAD_SIZE) {
                // std::cout<<"当前的长度是："<<len<<"被截断之后是:"<<MAX_PAYLOAD_SIZE<<std::endl;
                len = static_cast<uint32_t>(MAX_PAYLOAD_SIZE);

            }
        } else if constexpr (OVERSIZE_POLICY == OversizePolicy::Drop) {
            if (len > MAX_PAYLOAD_SIZE) {
                return Meta{nullptr, nullptr, 0};
            }
        }

        const size_t need = static_cast<size_t>(len) + HEADER_SIZE;
        while (true) {
            auto state = check_space(write_t, read_cache, need);

            if (state == WriteState::OK) {
                Meta meta{ptr(write_t), ptr(write_t), need};

                Header header(HeaderType::data, static_cast<uint32_t>(need));
                append(meta, &header, HEADER_SIZE);

                write_t += need;
                return meta;
            }

            if (state == WriteState::NEED_WRAP) {
                size_t write_off = write_t & mask;
                uint32_t padding_len =
                    static_cast<uint32_t>(capacity - write_off);

                // 尾部连 Header 都放不下，直接跳过去，不写 padding header
                if (padding_len < HEADER_SIZE) {
                    write_t += padding_len;
                    write_pos.store(write_t, std::memory_order_release);
                    continue;
                }

                Header header(HeaderType::padding, padding_len);
                std::memcpy(ptr(write_t), &header, HEADER_SIZE);

                write_t += padding_len;
                // 先发布 padding，否则队列满时消费者无法跨过队尾。
                write_pos.store(write_t, std::memory_order_release);
                continue;
            }

            read_cache = read_pos.load(std::memory_order_acquire);
            if (check_space(write_t, read_cache, need) == WriteState::NO_SPACE) {
                // 日志不反压网络线程：队列满时丢弃当前条目。
                return Meta{nullptr, nullptr, 0};
            }
        }
    }

    static void append(Meta& msg, const void* data, size_t len) {
        assert(msg.cur != nullptr);

        if (msg.len >= len) {
            std::memcpy(msg.cur, data, len);
            msg.cur += len;
            msg.len -= len;
        } else {
            if constexpr (OVERSIZE_POLICY == OversizePolicy::Truncate) {
                if (msg.len == 0) return;

                std::memcpy(msg.cur, data, msg.len);
                msg.cur += msg.len;
                msg.len = 0;
            } else {
                assert(false && "SpscByteQueue append overflow");
            }
        }
    }

    static const char* remove(Meta& msg, size_t len) {
        auto* p = msg.data();

        if (msg.len >= len) {
            msg.cur += len;
            msg.len -= len;
            return p;
        }

        if constexpr (OVERSIZE_POLICY == OversizePolicy::Truncate) {
            msg.cur += msg.len;
            msg.len -= msg.len;
            return nullptr;
        }

        throw std::runtime_error(
            std::to_string(msg.len) + " " +
            std::to_string(len) + " SpscByteQueue remove overflow"
        );

    }

    void commit_write() {
        write_pos.store(write_t, std::memory_order_release);
    }

    void apply_read() {
        assert(guard == 0xDEADBEEFCAFEBABE);
        write_cache = write_pos.load(std::memory_order_acquire);
    }

    Meta next_msg() {
        while (true) {
            if (read_t == write_cache) {
                return Meta{nullptr, nullptr, 0};
            }

            size_t read_off = read_t & mask;

            // 这种情况对应生产者尾部不足 HEADER_SIZE，直接跳过
            if (capacity - read_off < HEADER_SIZE) {
                read_t += capacity - read_off;
                continue;
            }

            Header header{};
            std::memcpy(&header, ptr(read_t), HEADER_SIZE);

            if (header.isPadding()) {
                read_t += header.getLength();
                continue;
            }

            assert(header.isData());
            assert(header.getLength() >= HEADER_SIZE);
            assert(header.getLength() < capacity);

            auto total_len = header.getLength();
            auto payload_len = total_len - HEADER_SIZE;

            Meta res{
                ptr(read_t),
                ptr(read_t + HEADER_SIZE),
                payload_len
            };

            read_t += total_len;
            return res;
        }
    }

    void commit_read() {
        read_pos.store(read_t, std::memory_order_release);
    }

private:
    char* ptr(size_t cursor) {
        return buffer + (cursor & mask);
    }

private:
    uint64_t thread_id = __thread_id__;

    // 消费者本地绝对游标
    size_t read_t{0};
    size_t write_cache{0};

    // 生产者本地绝对游标
    size_t write_t{0};
    size_t read_cache{0};
    size_t spin = 0;
    uint64_t guard = 0xDEADBEEFCAFEBABE;

    alignas(64) std::atomic<size_t> write_pos{0};
    alignas(64) std::atomic<size_t> read_pos{0};

    char* buffer{nullptr};
};




// template<size_t N = M_SPSCSIZE,OversizePolicy OVERSIZE_POLICY = OversizePolicy::Truncate>
// class SpscByteQueue {
// public:
//     // static_assert(N > 4);
//     static constexpr size_t HEADER_SIZE = sizeof(Header);
//     static constexpr size_t capacity = 1ULL << N;
//
//     struct Meta {
//         Meta(char* st, char* cur, size_t len)
//             : st(st), cur(cur), len(static_cast<uint32_t>(len)) {}
//
//         Meta() = default;
//
//         char* data() { return cur; }
//         uint32_t size() const { return len; }
//         explicit operator bool() const { return cur != nullptr && len > 0; }
//
//     private:
//         char* st{nullptr};
//         char* cur{nullptr};
//         uint32_t len{0};
//
//         friend class SpscByteQueue;
//     };
//
//     enum class WriteState {
//         OK,
//         NEED_WRAP,
//         NO_SPACE
//     };
//
//     SpscByteQueue()
//         : buffer(new char[capacity + HEADER_SIZE]) {
//         static_assert((capacity & (capacity - 1)) == 0, "capacity must be power of two");
//     }
//
//     ~SpscByteQueue() {
//         delete[] buffer;
//     }
//
//     SpscByteQueue(const SpscByteQueue&) = delete;
//     SpscByteQueue& operator=(const SpscByteQueue&) = delete;
//
//     SpscByteQueue(SpscByteQueue&&) = delete;
//     SpscByteQueue& operator=(SpscByteQueue&&) = delete;
//
//     WriteState check_space(size_t write_cursor,
//                            size_t read_cursor,
//                            size_t need) const {
//         if (need >= capacity) {
//             return WriteState::NO_SPACE;
//         }
//
//         if (write_cursor >= read_cursor) {
//             size_t tail_space = capacity - write_cursor;
//
//             if (need <= tail_space) {
//                 return WriteState::OK;
//             }
//
//             // 尾部不够，尝试换行到 0
//             // need < read_cursor 是为了保留一个字节，避免满/空歧义
//             if (need < read_cursor) {
//                 return WriteState::NEED_WRAP;
//             }
//
//             return WriteState::NO_SPACE;
//         }
//
//         // write_cursor < read_cursor，只能写在中间空洞
//         if (write_cursor + need < read_cursor) {
//             return WriteState::OK;
//         }
//
//         return WriteState::NO_SPACE;
//     }
//
//     Meta apply_write(uint32_t& len) {
//         static constexpr size_t MAX_PAYLOAD_SIZE = capacity - HEADER_SIZE - 1;
//
//         if constexpr (OVERSIZE_POLICY == OversizePolicy::Truncate) {
//             if (len > MAX_PAYLOAD_SIZE) {
//                 len = static_cast<uint32_t>(MAX_PAYLOAD_SIZE);
//             }
//         } else if constexpr (OVERSIZE_POLICY == OversizePolicy::Drop) {
//             if (len > MAX_PAYLOAD_SIZE) {
//                 return Meta{nullptr, nullptr, 0};
//             }
//         } else {
//             static_assert("错误参数");
//         }
//
//         const size_t need = static_cast<size_t>(len) + HEADER_SIZE;
//         Backoff backoff;
//
//         while (true) {
//             auto state = check_space(write_t, read_cache, need);
//
//             if (state == WriteState::OK) {
//                 Meta meta{ptr(write_t), ptr(write_t), need};
//
//                 Header header(HeaderType::data, static_cast<uint32_t>(need));
//                 append(meta, &header, HEADER_SIZE);
//
//                 write_t += need;
//                 if (write_t == capacity) {
//                     write_t = 0;
//                 }
//
//                 return meta;
//             }
//
//             if (state == WriteState::NEED_WRAP) {
//                 const uint32_t padding_len =
//                     static_cast<uint32_t>(capacity - write_t);
//
//                 Header header(HeaderType::padding, padding_len);
//                 std::memcpy(ptr(write_t), &header, HEADER_SIZE);
//
//                 write_t = 0;
//                 backoff.reset();
//                 continue;
//             }
//
//             read_cache = read_pos.load(std::memory_order_acquire);
//             backoff.pause();
//         }
//     }
//
//     static void append(Meta& msg, const void* data, size_t len) {
//         assert(msg.cur != nullptr);
//
//         if (msg.len >= len) {
//             std::memcpy(msg.cur, data, len);
//             msg.cur += len;
//             msg.len -= len;
//         } else {
//             if constexpr(OVERSIZE_POLICY == OversizePolicy::Truncate) {
//                 if (msg.len==0)return;
//                 std::memcpy(msg.cur, data, msg.len);
//                 msg.cur += msg.len;
//                 msg.len -= msg.len;
//             }else {
//                 assert(false && "SpscByteQueue append overflow");
//             }
//         }
//     }
//
//     static const char* remove(Meta& msg, size_t len) {
//         auto* p = msg.data();
//
//         if (msg.len >= len) {
//             msg.cur += len;
//             msg.len -= len;
//             return p;
//         }
//
//         throw std::runtime_error(
//             std::to_string(msg.len) + " " +
//             std::to_string(len) + " SpscByteQueue remove overflow"
//         );
//     }
//
//     void commit_write() {
//         write_pos.store(write_t, std::memory_order_release);
//     }
//
//     void apply_read() {
//         assert(guard == 0xDEADBEEFCAFEBABE);
//         write_cache = write_pos.load(std::memory_order_acquire);
//     }
//
//     Meta next_msg() {
//         while (true) {
//             if (read_t == write_cache) {
//                 return Meta{nullptr, nullptr, 0};
//             }
//
//             Header header{};
//             std::memcpy(&header, ptr(read_t), HEADER_SIZE);
//
//             if (header.isPadding()) {
//                 read_t += header.getLength();
//
//                 if (read_t >= capacity) {
//                     read_t = 0;
//                 }
//
//                 continue;
//             }
//
//             assert(header.isData());
//             assert(header.getLength() >= HEADER_SIZE);
//             assert(header.getLength() < capacity);
//
//             auto total_len = header.getLength();
//             auto payload_len = total_len - HEADER_SIZE;
//
//             Meta res{
//                 ptr(read_t),
//                 ptr(read_t + HEADER_SIZE),
//                 payload_len
//             };
//
//             read_t += total_len;
//             if (read_t == capacity) {
//                 read_t = 0;
//             }
//
//             return res;
//         }
//     }
//
//     void commit_read() {
//         read_pos.store(read_t, std::memory_order_release);
//     }
//
// private:
//     char* ptr(size_t off) {
//         return buffer + off;
//     }
//
// private:
//     uint64_t thread_id = __thread_id__;
//
//     size_t read_t{0};
//     size_t write_cache{0};
//
//     size_t write_t{0};
//     size_t read_cache{0};
//
//     uint64_t guard = 0xDEADBEEFCAFEBABE;
//
//     alignas(64) std::atomic<size_t> write_pos{0};
//     alignas(64) std::atomic<size_t> read_pos{0};
//
//     char* buffer{nullptr};
// };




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
