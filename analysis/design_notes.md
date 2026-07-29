# 框架设计笔记

## 1. 全局注册对象设计

### 放在哪里
- 基类：`service/service_node.hh`
- 注册表：`service/service_registry.hh`

### ServiceNode 关键成员
```cpp
class ServiceNode {
public:
    std::atomic<uint64_t> owner_thread_id_{0}; // 创建/归属线程的 OS thread id
    int      notify_fd_{-1};                   // eventfd，跨线程唤醒 epoll 用
    std::string service_name_;                 // 路由前缀

    // 从任意线程安全投递协程到本对象所在线程
    void submit(std::coroutine_handle<> h) {
        coro::scheduler_t::instance().spawn(h, owner_thread_id_);
        wakeup();
    }

    void wakeup() const {
        uint64_t v = 1;
        ::write(notify_fd_, &v, sizeof(v));
    }

    virtual void init() = 0;
};
```

### ServiceRegistry
```cpp
class ServiceRegistry {
    std::unordered_map<std::string, ServiceNode*> nodes_;
public:
    static ServiceRegistry& instance();
    void         reg(std::string name, ServiceNode* node);
    ServiceNode* find(const std::string& name) const;
};
```

---

## 2. 业务上下文设计

### 放在哪里
`service/context.hh`（替换原 `TaskContext`）

### RequestContext 关键成员
```cpp
struct RequestContext {
    // 连接信息
    int         fd;
    uint32_t    conn_id;        // 唯一连接 ID，防 ABA
    std::string remote_ip;
    uint16_t    remote_port{0};

    // 线程路由
    uint64_t    io_thread_id{0}; // 处理本连接的 IO 线程，response 写回用

    // 时序
    uint64_t    arrive_ms{0};    // 请求到达时间 timer::now_ms()

    // 路由
    std::string_view route;      // 已匹配路由（零拷贝）

    // 归属服务
    ServiceNode* service{nullptr}; // handler 内部可再 submit 给自己
};
```

---

## 3. 请求分发整体数据流

```
Looper (IO 线程)
  └─ 收到请求
       └─ 构建 RequestContext { fd, conn_id, io_thread_id, arrive_ms, route }
            │
            ▼
       Routes::dispatch()
            │  查 servicers_ → 找到 ServiceNode*，赋给 ctx.service
            │
            ▼
       node->submit(coroutine_handle)
            │  scheduler_t::spawn(h, owner_thread_id_)  投递到业务线程
            │  write(notify_fd_)                         唤醒业务线程 epoll
            │
            ▼
       业务线程 Looper
            │  event_fd 可读 → scheduler_t::flush() → run()
            │
            ▼
       handler(RequestContext& ctx, mem::Slice&&)
            │  ctx.io_thread_id → 把响应 submit 回 IO 线程写出
```

---

## 4. ServiceRegistry 线程安全问题

### 结论：两阶段初始化，不需要锁

```
Phase 1 — main 线程（单线程写）    Phase 2 — 多线程（只读）
──────────────────────────────      ──────────────────────────
new ServiceNode                     IO 线程：find()
reg() 注册                          业务线程：handle()
启动 Worker 线程
等待所有线程就绪 (Event::set)
开始 accept() ← 只有此后才有 find()
```

```cpp
int main() {
    // Phase 1：单线程注册，无需锁
    auto* svc = new atomTest();
    ServiceRegistry::instance().reg("/test", svc);

    Event ready;
    std::thread worker([&]{
        svc->owner_thread_id_ = get_os_thread_id(); // worker 线程内赋值
        svc->notify_fd_       = ::eventfd(0, EFD_NONBLOCK);
        svc->init();
        ready.set();           // 通知 main：绑定完成
        looper.event_loop();
    });

    co_await ready;            // happens-before 保证可见性
    acceptor.start_accept();   // Phase 2 开始，之后只读
}
```

**owner_thread_id_ 可见性**：用 Event 同步（happens-before）或改为 `std::atomic<uint64_t>`。

---

## 5. 运行时热替换：RCU vs shared_mutex

### RCU 三步骤
1. **Read**：读者 `atomic::load` 拿指针，不加锁，零开销
2. **Copy-Update**：写者深拷贝旧 map，在副本修改，`atomic::store` 替换指针
3. **Reclaim**：等所有持有旧指针的读者自然退出后，`delete` 旧数据

### 对比

| | shared_mutex | RCU |
|---|---|---|
| 读者开销 | 加共享锁 | 仅一次 atomic load |
| 写者等待 | 等读者释放锁 | 等读者自然退出 |
| 读者阻塞 | 可能被写者饿死 | 永不阻塞 |
| 实现复杂度 | 简单 | 复杂（回收时机） |
| 适合场景 | 读写都频繁 | 读极多、偶尔写 |

### 框架内 RCU 天然映射
- 每个协程 = 一个读者临界区
- 协程开始 = 拿旧指针；协程结束 = 读者退出
- 写者替换指针后，等所有线程 epoch 推进一次即可安全释放

### 实际建议
服务热替换频率极低（运维操作），**用 `shared_mutex` 足够**。  
更重要的是：替换时旧 ServiceNode 上可能还有正在跑的协程，  
需要实现**排水（drain）逻辑**等协程自然结束后再 `delete`。


`sessions` : `copilot --resume=28bc6f59-58f9-4041-ab4d-c04a232d5bc4`
