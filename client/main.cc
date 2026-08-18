//
// Created by an on 2026/8/18.
//
// 短连接压测：每次 connect -> 发一个 HTTP 请求 -> shutdown(SHUT_WR) -> recv 直到 EOF -> close。
// 用于测试服务端对短连接的处理能力（QPS / 吞吐）。
//

#include <atomic>
#include <chrono>
#include <cstdint>
#include <cstring>
#include <iostream>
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
    std::atomic<std::uint64_t> recvErrors{0};
    std::atomic<std::uint64_t> bytesReceived{0};
};

bool sendAll(int fd, const char* data, std::size_t size) {
    std::size_t sent = 0;
    while (sent < size) {
        ssize_t n = ::send(fd, data + sent, size - sent, MSG_NOSIGNAL);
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

// 接收响应到 buf，返回读到的字节数；超时返回 -2，出错返回 -1。
std::int64_t recvResponse(int fd, char* buf, std::size_t bufSize) {
    std::int64_t total = 0;

    // 设置 3 秒超时，避免永久阻塞
    struct timeval tv;
    tv.tv_sec = 3;
    tv.tv_usec = 0;
    ::setsockopt(fd, SOL_SOCKET, SO_RCVTIMEO, &tv, sizeof(tv));

    while (true) {
        ssize_t n = ::recv(fd, buf + total, bufSize - static_cast<std::size_t>(total), 0);
        if (n > 0) {
            total += static_cast<std::int64_t>(n);
            if (static_cast<std::size_t>(total) >= bufSize) {
                break;  // 缓冲区满了，先打印再看
            }
            continue;
        }
        if (n == 0) {
            return total;  // 对端关闭
        }
        if (errno == EAGAIN || errno == EWOULDBLOCK) {
            return total > 0 ? total : -2;  // 超时
        }
        if (errno == EINTR) {
            continue;
        }
        return -1;
    }
    return total;
}

void worker(
    std::atomic<std::uint64_t>& nextRequest,
    std::uint64_t totalRequests,
    const sockaddr_in& serverAddr,
    const std::string& request,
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
            stats.socketErrors.fetch_add(1, std::memory_order_relaxed);
            continue;
        }

        if (::connect(fd, reinterpret_cast<const sockaddr*>(&serverAddr),
                      sizeof(serverAddr)) < 0) {
            stats.connectErrors.fetch_add(1, std::memory_order_relaxed);
            ::close(fd);
            continue;
        }

        if (!sendAll(fd, request.data(), request.size())) {
            stats.sendErrors.fetch_add(1, std::memory_order_relaxed);
            ::close(fd);
            continue;
        }

        // 通知对端我们不再发送，让服务端读到 EOF 从而结束本次会话。
        ::shutdown(fd, SHUT_WR);

        char recvBuf[4096];
        const std::int64_t got = recvResponse(fd, recvBuf, sizeof(recvBuf));
        if (got < 0) {
            stats.recvErrors.fetch_add(1, std::memory_order_relaxed);
            std::cerr << "[请求 " << id << "] recv 失败 (errno=" << errno << ")\n";
        } else {
            // 打印收到的响应内容（调试用）
            std::string response(recvBuf, static_cast<std::size_t>(got));
            std::cout << "[请求 " << id << "] 收到响应 (" << got << " bytes): "
                      << response.substr(0, 200) << "\n";

            stats.bytesReceived.fetch_add(static_cast<std::uint64_t>(got),
                                          std::memory_order_relaxed);
            stats.success.fetch_add(1, std::memory_order_relaxed);
        }

        ::close(fd);
    }
}

int main(int argc, char** argv) {
    std::size_t concurrency = 1;
    std::uint64_t totalRequests = 5;
    std::uint16_t port = 9231;

    if (argc >= 2) {
        concurrency = static_cast<std::size_t>(std::stoull(argv[1]));
    }
    if (argc >= 3) {
        totalRequests = std::stoull(argv[2]);
    }
    if (argc >= 4) {
        port = static_cast<std::uint16_t>(std::stoul(argv[3]));
    }

    if (concurrency == 0) {
        std::cerr << "concurrency must > 0\n";
        return 1;
    }

    const std::string request =
        "GET /ping HTTP/1.1\r\n"
        "Host: 127.0.0.1\r\n"
        "Connection: close\r\n"
        "\r\n";

    sockaddr_in addr{};
    addr.sin_family = AF_INET;
    addr.sin_port = htons(port);
    if (::inet_pton(AF_INET, "127.0.0.1", &addr.sin_addr) != 1) {
        std::cerr << "inet_pton failed\n";
        return 1;
    }

    Stats stats;
    std::atomic<std::uint64_t> nextRequest{0};

    std::vector<std::thread> threads;
    threads.reserve(concurrency);

    std::cout << "开始压测（短连接）\n"
              << "并发数: " << concurrency << '\n'
              << "总请求数: " << totalRequests << '\n'
              << "目标: 127.0.0.1:" << port << '\n';

    auto begin = std::chrono::steady_clock::now();

    for (std::size_t i = 0; i < concurrency; ++i) {
        threads.emplace_back(worker, std::ref(nextRequest), totalRequests,
                             std::cref(addr), std::cref(request), std::ref(stats));
    }

    for (auto& t : threads) {
        t.join();
    }

    auto end = std::chrono::steady_clock::now();
    const double seconds = std::chrono::duration<double>(end - begin).count();

    const auto success = stats.success.load(std::memory_order_relaxed);
    const auto socketErrors = stats.socketErrors.load(std::memory_order_relaxed);
    const auto connectErrors = stats.connectErrors.load(std::memory_order_relaxed);
    const auto sendErrors = stats.sendErrors.load(std::memory_order_relaxed);
    const auto recvErrors = stats.recvErrors.load(std::memory_order_relaxed);
    const auto bytesReceived = stats.bytesReceived.load(std::memory_order_relaxed);

    const double qps = seconds > 0 ? static_cast<double>(success) / seconds : 0.0;
    const double recvMB = seconds > 0
                              ? static_cast<double>(bytesReceived) / 1024.0 / 1024.0 / seconds
                              : 0.0;

    std::cout << "\n========== RESULT ==========\n"
              << "耗时:        " << seconds << " s\n"
              << "成功请求:    " << success << '\n'
              << "Socket错误:  " << socketErrors << '\n'
              << "Connect错误: " << connectErrors << '\n'
              << "Send错误:    " << sendErrors << '\n'
              << "Recv错误:    " << recvErrors << '\n'
              << "QPS:         " << qps << '\n'
              << "接收吞吐:    " << recvMB << " MB/s\n"
              << "============================\n";

    return 0;
}
