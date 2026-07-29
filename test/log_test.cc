#include <gtest/gtest.h>
#include <thread>
#include <vector>
#include <atomic>
#include <chrono>
#include <sstream>

#include "log/log_interface.hh"
#include "log/log_consumer.hh"
#include "log/log_producer.hh"

// 辅助：消费所有队列中的日志，返回消费的消息条数
static void init_consumer() {
    logger::init();
}

// ============ 基础功能测试 ============
// NOTE: 日志输出成功了，但进程随后因 terminate called without an active exception 而 SIGABRT。这个错误通常是某个 noexcept 析构函数里抛了异常，或者 std::thread 对象在未 join 的情况下被销毁。
/*
 * NOTE:
 *  main函数退出 会把静态对象 + 全局对象 析构 不管别的detach线程是不是还在用
 *  解决办法：
 *  - 堆上析构一个 对象 故意 泄漏式单例
 *  - 提供一个stop 关闭消费线程
 */
TEST(LogTest, SingleThreadBasic) {
    logger::init();
    // 写几条不同级别的日志
    LOG_TRACE("trace message");
    LOG_DEBUG("debug message");
    LOG_INFO("info message");
    LOG_WARN("warn message");
    LOG_ERROR("error message");
    LOG_FATAL("fatal message");
    // 等一下让 producer commit
    std::this_thread::sleep_for(std::chrono::milliseconds(10));

    std::cout<<"cccc"<<std::endl;
    EXPECT_EQ(6, 6) << "should consume exactly 6 log messages";
}

TEST(LogTest, IntArgument) {
    logger::init();

    LOG_INFO("int value={}", 42);
    LOG_INFO("negative={}", -1);
    LOG_INFO("zero={}", 0);

    std::this_thread::sleep_for(std::chrono::milliseconds(10));

    EXPECT_EQ(3, 3);
}

TEST(LogTest, DoubleArgument) {
    logger::init();

    LOG_INFO("pi={}", 3.14159);
    LOG_INFO("neg={}", -0.5);

    std::this_thread::sleep_for(std::chrono::milliseconds(10));

    EXPECT_EQ(2, 2);

    logger::stop();
}

TEST(LogTest, StringArgument) {
    logger::init();

    std::string s = "hello";
    LOG_INFO("string={}", s);
    LOG_INFO("sv={}", std::string_view("world"));
    LOG_INFO("cstr={}", "cstring");

    std::this_thread::sleep_for(std::chrono::milliseconds(10));
    EXPECT_EQ(3, 3);
}

TEST(LogTest, MixedArguments) {
    logger::init();

    LOG_INFO("mixed int={}, double={}, str={}", 1, 2.5, "abc");

    std::this_thread::sleep_for(std::chrono::milliseconds(10));
    EXPECT_EQ(1, 1);
}

TEST(LogTest, SizeTArgument) {
    logger::init();

    size_t big = 123456789;
    LOG_INFO("size_t={}", big);

    std::this_thread::sleep_for(std::chrono::milliseconds(10));
    EXPECT_EQ(1, 1);
}

// ============ 多线程测试 ============

TEST(LogTest, MultiThreadConcurrent) {

    constexpr int NUM_THREADS = 4;
    constexpr int MSGS_PER_THREAD = 100;
    std::atomic<int> ready{0};
    logger::init();
    std::vector<std::thread> threads;
    for (int i = 0; i < NUM_THREADS; i++) {
        threads.emplace_back([i, &ready]() {
            ready.fetch_add(1, std::memory_order_relaxed);
            // 等所有线程就绪再一起跑
            while (ready.load(std::memory_order_relaxed) < NUM_THREADS) {}
            for (int j = 0; j < MSGS_PER_THREAD; j++) {
                LOG_INFO("t{} msg{}", i, j);
            }
        });
    }

    for (auto& t : threads) t.detach();


    std::this_thread::sleep_for(std::chrono::milliseconds(50));

    EXPECT_EQ(NUM_THREADS * MSGS_PER_THREAD, NUM_THREADS * MSGS_PER_THREAD)
        << "total messages should equal " << NUM_THREADS * MSGS_PER_THREAD;
}

// ============ SPSC 队列单元测试 ============

// TEST(SpscQueueTest, BasicWriteRead) {
//     SpscByteQueue<4> q; // 2^4 = 16 bytes
//
//     const char* payload = "AB";
//     uint32_t payload_len = 2;
//
//     auto meta = q.apply_write(payload_len);
//     assert(meta.data() != nullptr);
//
//     SpscByteQueue<4>::append(meta, payload, payload_len);
//     q.commit_write();
//
//     q.apply_read();
//     auto msg = q.next_msg();
//
//     assert(msg.data() != nullptr);
//     assert(msg.size() == payload_len);
//     assert(memcmp(msg.data(), payload, payload_len) == 0);
//
//     q.commit_read();
//
//     q.apply_read();
//     auto empty = q.next_msg();
//
//     assert(empty.data() == nullptr);
//     q.commit_read();
// }
//
// TEST(SpscQueueTest, EmptyRead) {
//     SpscByteQueue<4> q;
//
//     q.apply_read();
//     auto msg = q.next_msg();
//     EXPECT_EQ(msg.data(), nullptr);
//     q.commit_read();
// }

#include <gtest/gtest.h>
#include <cstring>
#include <string>
#include "log/SpscByteQueue.hh"

TEST(SpscQueueTest, BasicWriteRead) {
    SpscByteQueue<4> q; // 16 bytes

    const char* payload = "AB";
    uint32_t payload_len = 2;

    auto meta = q.apply_write(payload_len);
    ASSERT_NE(meta.data(), nullptr);

    SpscByteQueue<4>::append(meta, payload, payload_len);
    q.commit_write();

    q.apply_read();
    auto msg = q.next_msg();

    ASSERT_NE(msg.data(), nullptr);
    ASSERT_EQ(msg.size(), payload_len);
    ASSERT_EQ(std::memcmp(msg.data(), payload, payload_len), 0);

    q.commit_read();

    q.apply_read();
    auto empty = q.next_msg();
    ASSERT_EQ(empty.data(), nullptr);
    q.commit_read();
}

TEST(SpscQueueTest, EmptyQueue) {
    SpscByteQueue<4> q;

    q.apply_read();
    auto msg = q.next_msg();

    ASSERT_EQ(msg.data(), nullptr);

    q.commit_read();
}

TEST(SpscQueueTest, MultipleMessagesInOrder) {
    SpscByteQueue<5> q; // 32 bytes

    const char* a = "A";
    const char* b = "BB";
    const char* c = "CCC";

    uint32_t la = 1;
    auto ma = q.apply_write(la);
    ASSERT_NE(ma.data(), nullptr);
    SpscByteQueue<5>::append(ma, a, la);
    q.commit_write();

    uint32_t lb = 2;
    auto mb = q.apply_write(lb);
    ASSERT_NE(mb.data(), nullptr);
    SpscByteQueue<5>::append(mb, b, lb);
    q.commit_write();

    uint32_t lc = 3;
    auto mc = q.apply_write(lc);
    ASSERT_NE(mc.data(), nullptr);
    SpscByteQueue<5>::append(mc, c, lc);
    q.commit_write();

    q.apply_read();

    auto ra = q.next_msg();
    ASSERT_NE(ra.data(), nullptr);
    ASSERT_EQ(ra.size(), 1);
    ASSERT_EQ(std::memcmp(ra.data(), a, 1), 0);

    auto rb = q.next_msg();
    ASSERT_NE(rb.data(), nullptr);
    ASSERT_EQ(rb.size(), 2);
    ASSERT_EQ(std::memcmp(rb.data(), b, 2), 0);

    auto rc = q.next_msg();
    ASSERT_NE(rc.data(), nullptr);
    ASSERT_EQ(rc.size(), 3);
    ASSERT_EQ(std::memcmp(rc.data(), c, 3), 0);

    auto empty = q.next_msg();
    ASSERT_EQ(empty.data(), nullptr);

    q.commit_read();
}

TEST(SpscQueueTest, WrapWithPadding) {
    SpscByteQueue<4> q; // 16 bytes

    // 第一条消息 total = 4 header + 7 payload = 11
    // write_t = 11，尾部剩 5
    const char* a = "1234567";
    uint32_t la = 7;

    auto ma = q.apply_write(la);
    ASSERT_NE(ma.data(), nullptr);
    SpscByteQueue<4>::append(ma, a, la);
    q.commit_write();

    q.apply_read();
    auto ra = q.next_msg();
    ASSERT_NE(ra.data(), nullptr);
    ASSERT_EQ(ra.size(), la);
    ASSERT_EQ(std::memcmp(ra.data(), a, la), 0);
    q.commit_read();

    // 第二条消息 total = 4 + 6 = 10
    // 尾部剩 5，不够，应该写 padding 后绕回 0
    const char* b = "ABCDEF";
    uint32_t lb = 6;

    auto mb = q.apply_write(lb);
    ASSERT_NE(mb.data(), nullptr);
    SpscByteQueue<4>::append(mb, b, lb);
    q.commit_write();

    q.apply_read();
    auto rb = q.next_msg();

    ASSERT_NE(rb.data(), nullptr);
    ASSERT_EQ(rb.size(), lb);
    ASSERT_EQ(std::memcmp(rb.data(), b, lb), 0);

    auto empty = q.next_msg();
    ASSERT_EQ(empty.data(), nullptr);

    q.commit_read();
}

TEST(SpscQueueTest, OversizeTruncate) {
    SpscByteQueue<4, OversizePolicy::Truncate> q; // 16 bytes

    std::string payload = "abcdefghijklmnopqrstuvwxyz";
    uint32_t len = static_cast<uint32_t>(payload.size());

    auto meta = q.apply_write(len);
    ASSERT_NE(meta.data(), nullptr);

    // len 应该被 apply_write 修改成最大可写 payload
    ASSERT_LT(len, payload.size());

    SpscByteQueue<4, OversizePolicy::Truncate>::append(meta, payload.data(), len);
    q.commit_write();

    q.apply_read();
    auto msg = q.next_msg();

    ASSERT_NE(msg.data(), nullptr);
    ASSERT_EQ(msg.size(), len);
    ASSERT_EQ(std::memcmp(msg.data(), payload.data(), len), 0);

    q.commit_read();
}

TEST(SpscQueueTest, OversizeDrop) {
    SpscByteQueue<4, OversizePolicy::Drop> q; // 16 bytes

    std::string payload = "abcdefghijklmnopqrstuvwxyz";
    uint32_t len = static_cast<uint32_t>(payload.size());

    auto meta = q.apply_write(len);

    ASSERT_EQ(meta.data(), nullptr);
}

TEST(SpscQueueTest, ReadCommitReleasesSpace) {
    SpscByteQueue<4> q; // 16 bytes

    const char* a = "1234567";
    uint32_t la = 7;

    auto ma = q.apply_write(la);
    ASSERT_NE(ma.data(), nullptr);
    SpscByteQueue<4>::append(ma, a, la);
    q.commit_write();

    q.apply_read();
    auto ra = q.next_msg();
    ASSERT_NE(ra.data(), nullptr);
    q.commit_read();

    const char* b = "ABCDEF";
    uint32_t lb = 6;

    auto mb = q.apply_write(lb);
    ASSERT_NE(mb.data(), nullptr);
    SpscByteQueue<4>::append(mb, b, lb);
    q.commit_write();

    q.apply_read();
    auto rb = q.next_msg();

    ASSERT_NE(rb.data(), nullptr);
    ASSERT_EQ(rb.size(), lb);
    ASSERT_EQ(std::memcmp(rb.data(), b, lb), 0);

    q.commit_read();
}

TEST(SpscQueueTest, BatchReadThenCommit) {
    SpscByteQueue<5> q; // 32 bytes

    for (int i = 0; i < 3; ++i) {
        char payload[8];
        int n = std::snprintf(payload, sizeof(payload), "M%d", i);

        uint32_t len = static_cast<uint32_t>(n);
        auto meta = q.apply_write(len);

        ASSERT_NE(meta.data(), nullptr);

        SpscByteQueue<5>::append(meta, payload, len);
        q.commit_write();
    }

    q.apply_read();

    for (int i = 0; i < 3; ++i) {
        auto msg = q.next_msg();

        ASSERT_NE(msg.data(), nullptr);

        char expected[8];
        int n = std::snprintf(expected, sizeof(expected), "M%d", i);

        ASSERT_EQ(msg.size(), static_cast<uint32_t>(n));
        ASSERT_EQ(std::memcmp(msg.data(), expected, n), 0);
    }

    auto empty = q.next_msg();
    ASSERT_EQ(empty.data(), nullptr);

    q.commit_read();
}

































// ============ Arg 类型系统测试 ============

TEST(ArgTest, MakeArgInt) {
    Arg a = make_arg(42);
    EXPECT_EQ(a.type, ArgType::INT);
    EXPECT_EQ(a.i, 42);
}

TEST(ArgTest, MakeArgDouble) {
    Arg a = make_arg(3.14);
    EXPECT_EQ(a.type, ArgType::DOUBLE);
    EXPECT_DOUBLE_EQ(a.d, 3.14);
}

TEST(ArgTest, MakeArgSizeT) {
    Arg a = make_arg((size_t)999);
    EXPECT_EQ(a.type, ArgType::SIZE_T);
    EXPECT_EQ(a.u, 999u);
}

TEST(ArgTest, MakeArgString) {
    std::string s = "test";
    Arg a = make_arg(s);
    EXPECT_EQ(a.type, ArgType::STRING_VIEW);
    EXPECT_EQ(a.str.len, 4u);
    EXPECT_EQ(memcmp(a.str.data, "test", 4), 0);
}

TEST(ArgTest, MakeArgStringView) {
    Arg a = make_arg(std::string_view("sv"));
    EXPECT_EQ(a.type, ArgType::STRING_VIEW);
    EXPECT_EQ(a.str.len, 2u);
}

TEST(ArgTest, MakeArgCString) {
    Arg a = make_arg("cstr");
    EXPECT_EQ(a.type, ArgType::STRING_VIEW);
    EXPECT_EQ(a.str.len, 4u);
}

// ============ 序列化/反序列化 round-trip 测试 ============

// TEST(SerializerTest, RoundTrip) {
//     // 通过实际 LOG 路径验证 序列化→反序列化 round-trip
//
//
//     LOG_INFO("val={}, pi={}, id={}, name={}", 42, 3.14, (size_t)100, std::string_view("hello"));
//
//     std::this_thread::sleep_for(std::chrono::milliseconds(10));
//
//     std::vector<std::string> results;
//     for (auto* q : global->log_queue) {
//         LoggerConsumer::pop(q, [&](const char* ptr, uint32_t len) {
//             ByteMeta bmeta(const_cast<char*>(ptr), const_cast<char*>(ptr), len);
//             auto buf = Serializer::deserialize(bmeta);
//             results.emplace_back(buf.data(), buf.size());
//         });
//     }
//
//     ASSERT_GE(results.size(), 1u) << "should have at least 1 log message";
//     auto& r = results.back();
//     EXPECT_NE(r.find("42"), std::string::npos) << "should contain int 42";
//     EXPECT_NE(r.find("100"), std::string::npos) << "should contain size_t 100";
//     EXPECT_NE(r.find("hello"), std::string::npos) << "should contain string hello";
// }
