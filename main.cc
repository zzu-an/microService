
#include <cerrno>
#include <cstring>

#include "Business/atomTest.hh"
#include "coro/future/Lazy.hh"
#include "log/log_consumer.hh"
#include "log/log_interface.hh"
#include "pool/thread/thread_pool.hh"
#include "routes/routes.hh"

#include "third/refl/reflectToString.hh"
#include "socket/timer.hh"
#include "timer/timer_awaiter.hh"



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

    auto ex = co_await CurrentExecutor{};
    LOG_DEBUG("之前,{},{}",get_os_thread_id(),ctx->thread_id);
    co_await switch_awaiter(ex,ctx);

    LOG_DEBUG("之后,{}",get_os_thread_id());

}


int main() {


    LOG_DEBUG("[1] 准备创建 Acceptor");
    Acceptor server = Acceptor("127.0.0.1",9231);
    LOG_DEBUG("[2] socket fd={}", server.fd());
    if (!server.listen()) {
        LOG_ERROR("[ERROR] listen 失败, errno={}: {}", errno, strerror(errno));
        exit(-1);
    }

    logger::init();
    init_running_context(&server);



    if (Routes::actions_.count("/ping")>0) {
        LOG_DEBUG("存在ping信号 ");
    }else {
        LOG_DEBUG("不存在ping信号");
        exit(-1);
    }

    LOG_DEBUG("[A] 开始执行 test()");
    auto* t = Worker::CreateWorker();
    auto* t1 = Worker::CreateWorker();
    auto* t2 = Worker::CreateWorker();
    auto* t3 = Worker::CreateWorker();
    auto* _1 = Worker::CreateWorker();
    auto* _2 = Worker::CreateWorker();
    auto* _3 = Worker::CreateWorker();
    auto* _4 = Worker::CreateWorker();


    LOG_DEBUG("t2_id:{}",t2->thread_id);
    foo_(_3).via(&global_workers).detach();

    LOG_DEBUG("[B] test() resume 完成");

    LOG_DEBUG("[C] scheduler run #1");
    get_running_context()->sched->run();
    LOG_DEBUG("[D] scheduler run #1 完成");

    LOG_DEBUG("[E] scheduler run #2");
    get_running_context()->sched->run();
    LOG_DEBUG("[F] scheduler run #2 完成");


    LOG_DEBUG("[5] init 完成, 进入事件循环");
    while (true) {
        // LOG_DEBUG("[6] epoll_wait 等待中...");
        get_running_context()->looper->event_loop();
        get_running_context()->sched->run();
    }

    // sleep(3);
}

