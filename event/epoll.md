# 常见 socket 情况对应的 epoll_event

| 场景             | epoll_event 设置                | 说明                         |
|------------------|---------------------------------|------------------------------|
| 监听可读         | EPOLLIN                         | 有数据可读/新连接到来        |
| 监听可写         | EPOLLOUT                        | 可写入数据                   |
| 边缘触发         | EPOLLIN | EPOLLET                 | 高性能，需一次性读完/写完    |
| 水平触发         | EPOLLIN                         | 默认，数据未处理会持续通知   |
| 监听异常         | EPOLLERR                        | 发生错误                     |
| 监听关闭         | EPOLLHUP                        | 对端关闭/断开                |
| 监听读写         | EPOLLIN | EPOLLOUT                | 同时监听读写                 |
| 监听优先级数据   | EPOLLPRI                        | 有紧急数据（带外数据）        |
| 监听全部         | EPOLLIN | EPOLLOUT | EPOLLERR | EPOLLHUP | EPOLLET | 适合高性能场景，需自行处理所有情况 |

## 说明
- EPOLLIN：可读
- EPOLLOUT：可写
- EPOLLET：边缘触发（高性能）
- EPOLLERR：错误
- EPOLLHUP：挂起/关闭
- EPOLLPRI：优先级数据

实际使用时可根据需求组合使用。

---

# 常用 epoll_event 组合用法示例

1. **监听可读（水平触发）**
   ```cpp
   event.events = EPOLLIN;
   ```
2. **监听可读（边缘触发）**
   ```cpp
   event.events = EPOLLIN | EPOLLET;
   ```
3. **监听可写（边缘触发）**
   ```cpp
   event.events = EPOLLOUT | EPOLLET;
   ```
4. **监听可读可写（边缘触发）**
   ```cpp
   event.events = EPOLLIN | EPOLLOUT | EPOLLET;
   ```
5. **监听可读、异常、关闭（边缘触发）**
   ```cpp
   event.events = EPOLLIN | EPOLLERR | EPOLLHUP | EPOLLET;
   ```
6. **监听全部常用事件（高性能场景）**
   ```cpp
   event.events = EPOLLIN | EPOLLOUT | EPOLLERR | EPOLLHUP | EPOLLET;
   ```

## 说明
- 边缘触发（EPOLLET）适合高性能场景，需一次性处理完所有数据。
- 水平触发适合简单场景，未处理完会持续通知。
- 可根据实际需求灵活组合。
