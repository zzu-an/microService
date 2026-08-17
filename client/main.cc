// //
// // Created by an on 2026/8/15.
// //
//
// #include <iostream>
// #include <chrono>
// #include <cstring>
// #include <random>
// #include <sys/socket.h>
// #include <netinet/in.h>
// #include <unistd.h>
//
// int main() {
//     // 配置
//     const size_t maxPayloadLen = 2024;  // 最大长度
//     const int totalRequests = 10000;
//     size_t count = 0;
//     // 随机数生成器
//     std::mt19937 rng(std::random_device{}());
//     std::uniform_int_distribution<size_t> lenDist(1, maxPayloadLen);  // 随机长度 [1, maxPayloadLen]
//     std::uniform_int_distribution<int> charDist(32, 126);              // 随机可打印字符
//     auto start = std::chrono::high_resolution_clock::now();
//     for (int i = 0; i < totalRequests; ++i) {
//         // 生成随机长度的 payload
//         count++;
//         size_t payloadLen = lenDist(rng);
//         std::string payload(payloadLen, '\0');
//         for (size_t j = 0; j < payloadLen; ++j) {
//             payload[j] = static_cast<char>(charDist(rng));
//         }
//         payload = std::to_string(count) + " " + payload;
//
//         // 创建连接
//         int fd = socket(AF_INET, SOCK_STREAM, 0);
//         struct sockaddr_in addr{};
//         addr.sin_family = AF_INET;
//         addr.sin_port = htons(9231);
//         addr.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
//
//         connect(fd, (struct sockaddr*)&addr, sizeof(addr));
//
//         // 发送随机数据
//         send(fd, payload.data(), payload.size(), 0);
//
//         // 接收响应
//         // char buf[4096];
//         // recv(fd, buf, sizeof(buf), 0);
//
//         close(fd);
//     }
//
//     auto end = std::chrono::high_resolution_clock::now();
//     double elapsed = std::chrono::duration<double>(end - start).count();
//
//     std::cout << "总请求数: " << totalRequests << "\n";
//     std::cout << "总耗时: " << elapsed << "s\n";
//     std::cout << "QPS: " << totalRequests / elapsed << "\n";
//     std::cout << "平均延迟: " << elapsed * 1000 / totalRequests << "ms\n";
//
//     return 0;
// }

#include <atomic>
#include <chrono>
#include <cstring>
#include <iostream>
#include <random>
#include <string>
#include <thread>
#include <vector>

#include <arpa/inet.h>
#include <netinet/in.h>
#include <sys/socket.h>
#include <unistd.h>

struct Stats {
    std::atomic<std::uint64_t> success{0};
    std::atomic<std::uint64_t> socketErrors{0};
    std::atomic<std::uint64_t> connectErrors{0};
    std::atomic<std::uint64_t> sendErrors{0};
    std::atomic<std::uint64_t> bytesSent{0};
};

bool sendAll(int fd, const char* data, std::size_t size) {
    std::size_t sent = 0;

    while (sent < size) {
        ssize_t n = ::send(
            fd,
            data + sent,
            size - sent,
            MSG_NOSIGNAL
        );

        if (n > 0) {
            sent += static_cast<std::size_t>(n);
            continue;
        }

        if (n < 0 && errno == EINTR) {
            continue;
        }

        return false;
    }

    return true;
}

void worker(
    std::atomic<std::uint64_t>& nextRequest,
    std::uint64_t totalRequests,
    const sockaddr_in& serverAddr,
    const std::vector<std::string>& payloads,
    Stats& stats
) {
    while (true) {
        const std::uint64_t id =
            nextRequest.fetch_add(1, std::memory_order_relaxed);

        if (id >= totalRequests) {
            return;
        }

        int fd = ::socket(AF_INET, SOCK_STREAM, 0);

        if (fd < 0) {
            stats.socketErrors.fetch_add(
                1,
                std::memory_order_relaxed
            );
            continue;
        }

        if (::connect(
                fd,
                reinterpret_cast<const sockaddr*>(&serverAddr),
                sizeof(serverAddr)
            ) < 0) {

            stats.connectErrors.fetch_add(
                1,
                std::memory_order_relaxed
            );

            ::close(fd);
            continue;
        }

        const auto& payload =
            payloads[id % payloads.size()];

        if (!sendAll(
                fd,
                payload.data(),
                payload.size()
            )) {

            stats.sendErrors.fetch_add(
                1,
                std::memory_order_relaxed
            );

            ::close(fd);
            continue;
        }

        stats.bytesSent.fetch_add(
            payload.size(),
            std::memory_order_relaxed
        );

        stats.success.fetch_add(
            1,
            std::memory_order_relaxed
        );

        //
        // 这里直接 close。
        //
        // 你的服务端应该能正确处理：
        //
        // read(data)
        // read(...)
        // read == 0
        //
        // 并且不能因为 EOF 把前面已经收到的数据丢掉。
        //
        ::close(fd);
    }
}

int main(int argc, char** argv) {
    // ============================================================
    // 配置
    // ============================================================

    std::uint64_t totalRequests = 100000;
    std::size_t concurrency = 100;

    if (argc >= 2) {
        concurrency =
            static_cast<std::size_t>(
                std::stoull(argv[1])
            );
    }

    if (argc >= 3) {
        totalRequests =
            std::stoull(argv[2]);
    }

    constexpr std::uint16_t port = 9231;
    constexpr std::size_t maxPayloadLen = 2024;

    if (concurrency == 0) {
        std::cerr << "concurrency must > 0\n";
        return 1;
    }

    // ============================================================
    // 提前生成 payload
    //
    // 不把随机字符串生成时间算进正式 benchmark。
    // ============================================================

    constexpr std::size_t payloadPoolSize = 4096;

    std::vector<std::string> payloads;
    payloads.reserve(payloadPoolSize);

    std::mt19937 rng(std::random_device{}());

    std::uniform_int_distribution<std::size_t> lenDist(
        1,
        maxPayloadLen
    );

    std::uniform_int_distribution<int> charDist(
        32,
        126
    );

    for (std::size_t i = 0; i < payloadPoolSize; ++i) {
        const std::size_t len = lenDist(rng);

        std::string payload;
        payload.resize(len);

        for (char& c : payload) {
            c = static_cast<char>(charDist(rng));
        }

        payload =
            std::to_string(i)
            + " "
            + payload;

        payloads.push_back(std::move(payload));
    }

    // ============================================================
    // server addr
    // ============================================================

    sockaddr_in addr{};
    addr.sin_family = AF_INET;
    addr.sin_port = htons(port);

    if (::inet_pton(
            AF_INET,
            "127.0.0.1",
            &addr.sin_addr
        ) != 1) {

        std::cerr << "inet_pton failed\n";
        return 1;
    }

    // ============================================================
    // benchmark
    // ============================================================

    Stats stats;

    std::atomic<std::uint64_t> nextRequest{0};

    std::vector<std::thread> threads;
    threads.reserve(concurrency);

    std::cout
        << "开始压测\n"
        << "并发数: " << concurrency << '\n'
        << "总请求数: " << totalRequests << '\n'
        << "目标: 127.0.0.1:" << port << '\n';

    auto begin =
        std::chrono::steady_clock::now();

    for (std::size_t i = 0; i < concurrency; ++i) {
        threads.emplace_back(
            worker,
            std::ref(nextRequest),
            totalRequests,
            std::cref(addr),
            std::cref(payloads),
            std::ref(stats)
        );
    }

    for (auto& t : threads) {
        t.join();
    }

    auto end =
        std::chrono::steady_clock::now();

    const double seconds =
        std::chrono::duration<double>(
            end - begin
        ).count();

    const auto success =
        stats.success.load(std::memory_order_relaxed);

    const auto socketErrors =
        stats.socketErrors.load(std::memory_order_relaxed);

    const auto connectErrors =
        stats.connectErrors.load(std::memory_order_relaxed);

    const auto sendErrors =
        stats.sendErrors.load(std::memory_order_relaxed);

    const auto bytesSent =
        stats.bytesSent.load(std::memory_order_relaxed);

    const double qps =
        seconds > 0
            ? static_cast<double>(success) / seconds
            : 0.0;

    const double throughputMB =
        seconds > 0
            ? static_cast<double>(bytesSent)
                / 1024.0
                / 1024.0
                / seconds
            : 0.0;

    std::cout
        << "\n========== RESULT ==========\n"
        << "耗时:        " << seconds << " s\n"
        << "成功请求:    " << success << '\n'
        << "Socket错误:  " << socketErrors << '\n'
        << "Connect错误: " << connectErrors << '\n'
        << "Send错误:    " << sendErrors << '\n'
        << "QPS:         " << qps << '\n'
        << "发送吞吐:    " << throughputMB << " MB/s\n"
        << "============================\n";

    return 0;
}