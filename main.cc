
#include <cerrno>
#include <cstring>

#include "Business/atomTest.hh"
#include "log/log_consumer.hh"
#include "log/log_interface.hh"
#include "pool/thread/thread_pool.hh"
#include "routes/routes.hh"

#include "third/refl/reflectToString.hh"



future_t<void> test() {
    auto slice =  mem::Slice(new mem::MemoryPool(),120);
    std::string body = "dwadwad";
    slice.append(body.c_str(),body.size());

    auto func = Routes::actions_["/ping"];
    auto* obj = new atomTest();
    RequestContext ctx = RequestContext{
        1,
        -1,
        "test"
    };

    // scheduler_t::instance().run();

    LOG_DEBUG("准备获得响应");
    auto task = func(obj, ctx, std::move(slice));
    task.resume();
    auto response = co_await task.join();

    // scheduler_t::instance().run();

    if ( response.value->typeId()== TypeInfo<int>::id()) {
        LOG_DEBUG("当前是int类型响应");
        auto* result = dynamic_cast<Result<int>*>(response.value.get());

        if (result) {
            LOG_DEBUG("value={}", result->value);
        }
    }else {
        LOG_DEBUG("当前的TypeId是:{}",int(response.value.get()->typeId()));
    }

}

#include "event/looper.hh"
//
// int main() {
//     HighPerfClock::start();
//
//
//
//
//
//     auto sched = new scheduler_t();
//     sched->set_thread_id(get_os_thread_id());
//     tls_scheduler =  sched;
//
//     if (Routes::actions_.count("/ping")>0) {
//         LOG_DEBUG("存在ping信号 ");
//     }else {
//         LOG_DEBUG("不存在ping信号");
//         exit(-1);
//     }
//
//     LOG_DEBUG("[A] 开始执行 test()");
//     auto fut = test();
//     fut.resume();
//     LOG_DEBUG("[B] test() resume 完成");
//
//     LOG_DEBUG("[C] scheduler run #1");
//     current_scheduler().run();
//     LOG_DEBUG("[D] scheduler run #1 完成");
//
//     LOG_DEBUG("[E] scheduler run #2");
//     current_scheduler().run();
//     LOG_DEBUG("[F] scheduler run #2 完成");
//
//     LOG_DEBUG("[1] 准备创建 Acceptor");
//     Acceptor server = Acceptor("127.0.0.1",9231);
//     LOG_DEBUG("[2] socket fd={}", server.fd());
//     if (!server.listen()) {
//         LOG_ERROR("[ERROR] listen 失败, errno={}: {}", errno, strerror(errno));
//         exit(-1);
//     }
//     LOG_DEBUG("[3] listen 成功");
//     auto looper = Looper(&server);
//     LOG_DEBUG("[4] Looper 创建完成");
//     looper.init();
//     LOG_DEBUG("[5] init 完成, 进入事件循环");
//     while (true) {
//         LOG_DEBUG("[6] epoll_wait 等待中...");
//
//         looper.event_loop();
//     }
//
//     // sleep(3);
// }


int main() {
    SpscByteQueue<4> q; // 2^4 = 16 bytes

    // 写一条小消息
    const char* payload = "AB"; // 2 bytes
    uint32_t payload_len = 2;
    uint32_t total = payload_len + sizeof(Header);

    auto meta = q.apply_write(total);
    assert(meta.data()!=nullptr);

    // 写入 payload
    SpscByteQueue<4>::append(meta, payload, payload_len);
    q.commit_write();

    // 读出来
    q.apply_read();
    auto msg = q.next_msg();
    assert(meta.data()!=nullptr);
    assert(msg.size()==payload_len);
    assert(memcmp(msg.data(), payload, payload_len) == 0);
    q.commit_read();

    // 第二次读应该为空
    q.apply_read();
    auto empty = q.next_msg();
    assert(empty.data()== nullptr);
    q.commit_read();
}

