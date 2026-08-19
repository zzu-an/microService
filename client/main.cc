// 非阻塞短连接压测：每个线程用 epoll 管理多个并发连接
// 编译：g++ -O2 -std=c++17 -pthread benchmark_async.cpp -o benchmark_async

#include <atomic>
#include <chrono>
#include <cstdint>
#include <cstring>
#include <iostream>
#include <string>
#include <thread>
#include <vector>
#include <unordered_map>

#include <arpa/inet.h>
#include <fcntl.h>
#include <netinet/in.h>
#include <sys/epoll.h>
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

// 每个连接的状态
struct ConnState {
    std::uint64_t requestId;
    enum Phase { CONNECTING, SENDING, RECEIVING } phase;
    std::size_t sendOffset;     // 已发送字节数
    char recvBuf[4096];
    std::size_t recvTotal;      // 已接收字节数
};

static bool setNonblocking(int fd) {
    int flags = ::fcntl(fd, F_GETFL, 0);
    if (flags < 0) return false;
    return ::fcntl(fd, F_SETFL, flags | O_NONBLOCK) >= 0;
}

// 非阻塞发送，返回：true=全部发完, false=还有剩余, error=出错
static int trySend(int fd, const std::string& request, std::size_t& offset) {
    while (offset < request.size()) {
        ssize_t n = ::send(fd, request.data() + offset,
                           request.size() - offset, MSG_NOSIGNAL);
        if (n > 0) {
            offset += static_cast<std::size_t>(n);
            continue;
        }
        if (n < 0 && (errno == EAGAIN || errno == EWOULDBLOCK)) {
            return 0;  // 内核缓冲区满，等下次可写
        }
        if (n < 0 && errno == EINTR) {
            continue;
        }
        return -1;  // 真正的错误
    }
    return 1;  // 全部发完
}

// 非阻塞接收，返回：>0=收到字节数, 0=对端关闭, -1=出错, -2=还会来数据
static int tryRecv(int fd, char* buf, std::size_t bufSize, std::size_t& total) {
    while (total < bufSize) {
        ssize_t n = ::recv(fd, buf + total, bufSize - total, 0);
        if (n > 0) {
            total += static_cast<std::size_t>(n);
            continue;
        }
        if (n == 0) {
            return 0;  // 对端关闭，本次请求完成
        }
        if (n < 0 && (errno == EAGAIN || errno == EWOULDBLOCK)) {
            return -2;  // 暂时没有数据，等下次可读
        }
        if (n < 0 && errno == EINTR) {
            continue;
        }
        return -1;  // 真正的错误
    }
    return static_cast<int>(total);  // 缓冲区满了
}

void asyncWorker(
    std::atomic<std::uint64_t>& nextRequest,
    std::uint64_t totalRequests,
    const sockaddr_in& serverAddr,
    const std::string& request,
    Stats& stats,
    int maxConnsPerThread  // 每个线程同时维护的最大连接数
) {
    int epfd = ::epoll_create1(0);
    if (epfd < 0) {
        std::cerr << "epoll_create1 failed\n";
        return;
    }

    // fd -> 连接状态
    std::unordered_map<int, ConnState> conns;
    conns.reserve(static_cast<std::size_t>(maxConnsPerThread));

    auto launchConn = [&]() -> bool {
        std::uint64_t id = nextRequest.fetch_add(1, std::memory_order_relaxed);
        if (id >= totalRequests) return false;

        int fd = ::socket(AF_INET, SOCK_STREAM, 0);
        if (fd < 0) {
            stats.socketErrors.fetch_add(1, std::memory_order_relaxed);
            return true;  // 继续尝试
        }

        if (!setNonblocking(fd)) {
            ::close(fd);
            return true;
        }

        ConnState state{};
        state.requestId = id;
        state.phase = ConnState::CONNECTING;
        state.sendOffset = 0;
        state.recvTotal = 0;

        int ret = ::connect(fd, reinterpret_cast<const sockaddr*>(&serverAddr),
                            sizeof(serverAddr));
        if (ret < 0 && errno != EINPROGRESS) {
            stats.connectErrors.fetch_add(1, std::memory_order_relaxed);
            ::close(fd);
            return true;
        }

        // 注册到 epoll，监听可写（连接完成）
        struct epoll_event ev{};
        ev.events = EPOLLOUT | EPOLLIN | EPOLLET;  // ET 模式
        ev.data.fd = fd;
        ::epoll_ctl(epfd, EPOLL_CTL_ADD, fd, &ev);

        conns[fd] = state;
        return true;
    };

    // 先填满连接池
    for (int i = 0; i < maxConnsPerThread; ++i) {
        if (!launchConn()) break;
    }

    struct epoll_event events[256];

    while (!conns.empty()) {
        int nfds = ::epoll_wait(epfd, events, 256, 100);  // 100ms 超时
        if (nfds < 0) {
            if (errno == EINTR) continue;
            break;
        }

        for (int i = 0; i < nfds; ++i) {
            int fd = events[i].data.fd;
            auto it = conns.find(fd);
            if (it == conns.end()) continue;

            ConnState& cs = it->second;

            // 连接中 -> 检查是否连接成功
            if (cs.phase == ConnState::CONNECTING) {
                int err = 0;
                socklen_t len = sizeof(err);
                ::getsockopt(fd, SOL_SOCKET, SO_ERROR, &err, &len);
                if (err != 0) {
                    stats.connectErrors.fetch_add(1, std::memory_order_relaxed);
                    ::epoll_ctl(epfd, EPOLL_CTL_DEL, fd, nullptr);
                    ::close(fd);
                    conns.erase(it);
                    launchConn();  // 补一个新连接
                    continue;
                }
                cs.phase = ConnState::SENDING;
            }

            // 发送阶段
            if (cs.phase == ConnState::SENDING) {
                int ret = trySend(fd, request, cs.sendOffset);
                if (ret < 0) {
                    stats.sendErrors.fetch_add(1, std::memory_order_relaxed);
                    ::epoll_ctl(epfd, EPOLL_CTL_DEL, fd, nullptr);
                    ::close(fd);
                    conns.erase(it);
                    launchConn();
                    continue;
                }
                if (ret == 1) {
                    // 全部发完，半关闭写端
                    ::shutdown(fd, SHUT_WR);
                    cs.phase = ConnState::RECEIVING;

                    // socket 通常长期可写；发送完成后不再监听 EPOLLOUT。
                    struct epoll_event ev{};
                    ev.events = EPOLLIN | EPOLLET;
                    ev.data.fd = fd;
                    if (::epoll_ctl(epfd, EPOLL_CTL_MOD, fd, &ev) < 0) {
                        stats.sendErrors.fetch_add(1, std::memory_order_relaxed);
                        ::epoll_ctl(epfd, EPOLL_CTL_DEL, fd, nullptr);
                        ::close(fd);
                        conns.erase(it);
                        launchConn();
                        continue;
                    }
                }
            }

            // 接收阶段
            if (cs.phase == ConnState::RECEIVING) {
                int ret = tryRecv(fd, cs.recvBuf, sizeof(cs.recvBuf), cs.recvTotal);
                if (ret == 0) {
                    // 对端关闭，请求完成
                    stats.bytesReceived.fetch_add(cs.recvTotal, std::memory_order_relaxed);
                    stats.success.fetch_add(1, std::memory_order_relaxed);
                    ::epoll_ctl(epfd, EPOLL_CTL_DEL, fd, nullptr);
                    ::close(fd);
                    conns.erase(it);
                    launchConn();  // 补一个新连接
                } else if (ret < 0 && ret != -2) {
                    stats.recvErrors.fetch_add(1, std::memory_order_relaxed);
                    ::epoll_ctl(epfd, EPOLL_CTL_DEL, fd, nullptr);
                    ::close(fd);
                    conns.erase(it);
                    launchConn();
                }
                // ret == -2 表示还会来数据，什么都不做，等下次 epoll 通知
            }
        }
    }

    ::close(epfd);
}

int main(int argc, char** argv) {
    std::size_t threadCount = 3;
    std::uint64_t totalRequests = 100000;
    std::uint16_t port = 9231;
    int maxConnsPerThread = 200;  // 每个线程同时维护的连接数

    if (argc >= 2) threadCount = std::stoull(argv[1]);
    if (argc >= 3) totalRequests = std::stoull(argv[2]);
    if (argc >= 4) port = static_cast<std::uint16_t>(std::stoul(argv[3]));
    if (argc >= 5) maxConnsPerThread = std::stoi(argv[4]);

    const std::string request =
        "GET /ping HTTP/1.1\r\n"
        "Host: 127.0.0.1\r\n"
        "Connection: close\r\n"
        "\r\n";

    sockaddr_in addr{};
    addr.sin_family = AF_INET;
    addr.sin_port = htons(port);
    ::inet_pton(AF_INET, "127.0.0.1", &addr.sin_addr);

    Stats stats;
    std::atomic<std::uint64_t> nextRequest{0};

    std::cout << "开始异步压测（非阻塞 + epoll）\n"
              << "线程数: " << threadCount << '\n'
              << "每线程最大连接数: " << maxConnsPerThread << '\n'
              << "总请求数: " << totalRequests << '\n'
              << "目标: 127.0.0.1:" << port << '\n';

    auto begin = std::chrono::steady_clock::now();

    std::vector<std::thread> threads;
    for (std::size_t i = 0; i < threadCount; ++i) {
        threads.emplace_back(asyncWorker, std::ref(nextRequest), totalRequests,
                             std::cref(addr), std::cref(request),
                             std::ref(stats), maxConnsPerThread);
    }

    for (auto& t : threads) t.join();

    auto end = std::chrono::steady_clock::now();
    double seconds = std::chrono::duration<double>(end - begin).count();

    auto success = stats.success.load();
    double qps = seconds > 0 ? static_cast<double>(success) / seconds : 0.0;
    double recvMB = seconds > 0
        ? static_cast<double>(stats.bytesReceived.load()) / 1024.0 / 1024.0 / seconds
        : 0.0;

    std::cout << "\n========== RESULT ==========\n"
              << "耗时:        " << seconds << " s\n"
              << "成功请求:    " << success << '\n'
              << "Socket错误:  " << stats.socketErrors.load() << '\n'
              << "Connect错误: " << stats.connectErrors.load() << '\n'
              << "Send错误:    " << stats.sendErrors.load() << '\n'
              << "Recv错误:    " << stats.recvErrors.load() << '\n'
              << "QPS:         " << qps << '\n'
              << "接收吞吐:    " << recvMB << " MB/s\n"
              << "============================\n";

    return 0;
}
