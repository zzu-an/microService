
#include <cerrno>
#include <cstring>
#include <thread>
#include <charconv>
#include "Business/atomTest.hh"
#include "coro/future/Lazy.hh"
#include "log/log_consumer.hh"
#include "log/log_interface.hh"
#include "pool/thread/thread_pool.hh"
#include "routes/routes.hh"

#include "third/refl/reflectToString.hh"
#include "socket/timer.hh"



Lazy<void> test() {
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



    LOG_DEBUG("准备获得响应");
    auto res = co_await func(obj, ctx, std::move(slice));
    if ( res.value->typeId()== TypeInfo<int>::id()) {
        LOG_DEBUG("当前是int类型响应");
        auto* result = dynamic_cast<Result<int>*>(res.value.get());

        if (result) {
            LOG_DEBUG("value={}", result->value);
        }
    }else {
        LOG_DEBUG("当前的TypeId是:{}",int(res.value.get()->typeId()));
    }

}

#include "event/looper.hh"


Lazy<int> foo() {
    co_return 43;
}

Lazy<void> foo_(Executor::Context ctx) {
    // auto result = co_await foo().coAwaitTry();
    // if (result.hasError()) {
    //     LOG_DEBUG("产生异常，异常信息:{}",exceptionToString(result.getException()));
    // }else LOG_DEBUG("当前的结果是:{}",result.value());

    auto r = co_await foo();
    LOG_TRACE("当前的结果是:{}",r);
    auto ex = co_await CurrentExecutor{};
    LOG_DEBUG("之前,{},{}",get_os_thread_id(),ctx->thread_id);
    co_await switch_awaiter(ex,ctx);
    LOG_DEBUG("开始等待");
    co_await Sleep(5000);
    LOG_DEBUG("等待结束");
    LOG_DEBUG("之后,{}",get_os_thread_id());
    test().start([](auto t3) {});
}



int main(int argc, char* argv[]) {
    Acceptor server = Acceptor("127.0.0.1",9231);

    if (!server.listen()) {
        LOG_ERROR("[ERROR] listen 失败, errno={}: {}", errno, strerror(errno));
        exit(-1);
    }
    LOG_INFO("服务监听 {}:{}",server.getIp(),static_cast<uint64_t>(server.getPort()));

    logger::init();
    init_running_context(&server);






    unsigned worker_num = std::thread::hardware_concurrency();

    if (worker_num == 0) {

        worker_num = 4;

    }

    // 第一个参数指定 Worker 数量

    if (argc >= 2) {

        std::string_view arg{argv[1]};

        auto [ptr, ec] = std::from_chars(

            arg.data(),

            arg.data() + arg.size(),

            worker_num

        );

        if (ec != std::errc{} ||

            ptr != arg.data() + arg.size() ||

            worker_num == 0) {

            std::cerr

                << "Usage: " << argv[0] << " [worker_num]\n"

                << "Example: " << argv[0] << " 4\n";

            return EXIT_FAILURE;

            }

    }
    // 启动 N 个 worker 线程（I/O + 业务），主线程专职 accept + 分发
    for (unsigned i = 0; i < worker_num; ++i) {
        Worker::CreateWorker();
    }

    while (true) {
        // LOG_DEBUG("[6] epoll_wait 等待中...");
        get_running_context()->looper->event_loop();
        get_running_context()->sched->run();
    }

}

