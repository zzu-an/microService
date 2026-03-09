/************************************************************************
 * 文件名：example.cpp
 * 描述：
 * 依赖文件：
 *   - None
 ************************************************************************/
// ============================================================================
// 使用示例 & 测试 — SliceChannel 跨线程切片传输
// ============================================================================

#include "./slice_chance.hh"
#include <iostream>
#include <thread>
#include <chrono>
#include <vector>
#include <cstdio>
#include <string>

using namespace mempool;

// ---------------------------------------------------------------------------
// 辅助: 打印内存池统计
// ---------------------------------------------------------------------------
void print_pool_stats(const MemoryPool::Stats& stats) {
    std::printf("  ┌───────────┬────────┬───────┐\n");
    std::printf("  │ BlockSize │ Total  │ Used  │\n");
    std::printf("  ├───────────┼────────┼───────┤\n");
    for (size_t i = 0; i < kNumTiers; ++i) {
        auto& t = stats.tiers[i];
        const char* unit = "B";
        size_t display_size = t.block_size;
        if (display_size >= 1024) { display_size /= 1024; unit = "KB"; }
        std::printf("  │ %5zu %-2s  │ %5zu  │ %4zu  │\n",
                    display_size, unit, t.total_blocks, t.used_blocks);
    }
    std::printf("  └───────────┴────────┴───────┘\n");
}

// ---------------------------------------------------------------------------
// 测试 1: 基本 SPSC 传输
// ---------------------------------------------------------------------------
void test_basic_transfer() {
    std::printf("\n=== Test 1: Basic SPSC Transfer ===\n");
    SliceChannel<256> channel;

    // 生产者线程
    std::thread producer([&] {
        // 发送几条不同大小的数据
        const char* msgs[] = {
            "Hello",                                    // 几字节
            "This is a medium-length message for test", // 几十字节
        };
        for (auto* msg : msgs) {
            channel.send_blocking(msg, std::strlen(msg) + 1);
            std::printf("  [Producer] sent %zu bytes: \"%s\"\n",
                        std::strlen(msg) + 1, msg);
        }

        // 发送一个 4KB 的数据块
        std::vector<uint8_t> data_4k(4096, 0xAB);
        channel.send_blocking(data_4k.data(), data_4k.size());
        std::printf("  [Producer] sent 4KB block\n");

        // 发送一个 64KB 的数据块
        std::vector<uint8_t> data_64k(65536, 0xCD);
        channel.send_blocking(data_64k.data(), data_64k.size());
        std::printf("  [Producer] sent 64KB block\n");
    });

    // 消费者线程
    std::thread consumer([&] {
        int received = 0;
        while (received < 4) {
            auto slice = channel.try_recv();
            if (slice) {
                std::printf("  [Consumer] recv %zu bytes", slice->length());
                if (slice->length() <= 100) {
                    std::printf(": \"%s\"", reinterpret_cast<const char*>(slice->data()));
                }
                std::printf("\n");
                ++received;
                // slice 离开作用域自动归还内存到池
            } else {
                std::this_thread::yield();
            }
        }
    });

    producer.join();
    consumer.join();

    std::printf("  Pool stats after transfer:\n");
    print_pool_stats(channel.pool_stats());
}

// ---------------------------------------------------------------------------
// 测试 2: 零拷贝写入
// ---------------------------------------------------------------------------
void test_zero_copy() {
    std::printf("\n=== Test 2: Zero-Copy Write ===\n");
    SliceChannel<256> channel;

    std::thread producer([&] {
        // 获取空 slice, 直接写入
        auto slice = channel.acquire_slice(16384); // 16KB
        uint8_t* buf = slice.writable_data();
        for (int i = 0; i < 16384; ++i) {
            buf[i] = static_cast<uint8_t>(i & 0xFF);
        }
        slice.set_length(16384);
        channel.send_slice_blocking(std::move(slice));
        std::printf("  [Producer] zero-copy sent 16KB\n");
    });

    std::thread consumer([&] {
        while (true) {
            auto slice = channel.try_recv();
            if (slice) {
                // 验证数据
                bool ok = true;
                for (size_t i = 0; i < slice->length(); ++i) {
                    if (slice->data()[i] != static_cast<uint8_t>(i & 0xFF)) {
                        ok = false;
                        break;
                    }
                }
                std::printf("  [Consumer] recv 16KB, verify: %s\n",
                            ok ? "PASS" : "FAIL");
                break;
            }
            std::this_thread::yield();
        }
    });

    producer.join();
    consumer.join();
}

// ---------------------------------------------------------------------------
// 测试 3: 大块 (MB级) 传输
// ---------------------------------------------------------------------------
void test_large_block() {
    std::printf("\n=== Test 3: Large Block (1MB) Transfer ===\n");
    SliceChannel<256> channel;

    constexpr size_t kOneMB = 1024 * 1024;

    std::thread producer([&] {
        std::vector<uint8_t> data(kOneMB, 0x42);
        channel.send_blocking(data.data(), data.size());
        std::printf("  [Producer] sent 1MB block (direct alloc, not from pool)\n");
    });

    std::thread consumer([&] {
        while (true) {
            auto slice = channel.try_recv();
            if (slice) {
                std::printf("  [Consumer] recv %zu bytes (1MB)\n", slice->length());
                break;
            }
            std::this_thread::yield();
        }
    });

    producer.join();
    consumer.join();

    std::printf("  Pool stats (1MB not in slab pool):\n");
    print_pool_stats(channel.pool_stats());
}

// ---------------------------------------------------------------------------
// 测试 4: 吞吐量基准
// ---------------------------------------------------------------------------
void test_throughput() {
    std::printf("\n=== Test 4: Throughput Benchmark ===\n");
    SliceChannel<4096> channel;

    constexpr size_t kMessageSize = 256;
    constexpr size_t kNumMessages = 100000;

    std::atomic<bool> done{false};

    auto t_start = std::chrono::high_resolution_clock::now();

    std::thread producer([&] {
        uint8_t buf[kMessageSize];
        std::memset(buf, 0xAA, kMessageSize);
        for (size_t i = 0; i < kNumMessages; ++i) {
            channel.send_blocking(buf, kMessageSize);
        }
        done.store(true, std::memory_order_release);
    });

    std::thread consumer([&] {
        size_t count = 0;
        while (count < kNumMessages) {
            auto slice = channel.try_recv();
            if (slice) {
                ++count;
            } else {
                std::this_thread::yield();
            }
        }
    });

    producer.join();
    consumer.join();

    auto t_end = std::chrono::high_resolution_clock::now();
    auto us = std::chrono::duration_cast<std::chrono::microseconds>(t_end - t_start).count();

    std::printf("  %zu messages × %zu bytes\n", kNumMessages, kMessageSize);
    std::printf("  Time: %lld us\n", static_cast<long long>(us));
    if (us > 0) {
        double mps = static_cast<double>(kNumMessages) / (us / 1e6);
        double mbps = mps * kMessageSize / (1024 * 1024);
        std::printf("  Throughput: %.0f msg/s, %.1f MB/s\n", mps, mbps);
    }
}

// ---------------------------------------------------------------------------
int main() {
    std::printf("╔══════════════════════════════════════════╗\n");
    std::printf("║  Memory Pool + SPSC Slice Channel Test  ║\n");
    std::printf("╚══════════════════════════════════════════╝\n");

    test_basic_transfer();
    test_zero_copy();
    test_large_block();
    test_throughput();

    std::printf("\nAll tests completed.\n");
    return 0;
}
