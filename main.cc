
#include <cerrno>
#include <cstring>

#include "Business/atomTest.hh"
#include "log/log_consumer.hh"
#include "log/log_interface.hh"
#include "pool/thread/thread_pool.hh"
#include "routes/routes.hh"

#include "third/refl/reflectToString.hh"
#include "socket/timer.hh"
#include "timer/timer_awaiter.hh"


/*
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
    auto fut = test();
    fut.resume();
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
*/
struct task {
    struct promise_type;
    using handle_t = std::coroutine_handle<promise_type>;
    explicit task(handle_t h) : handle_(h) {}
    task(task&& other) noexcept
        : handle_(std::exchange(other.handle_, {})) {}
    task(const task&) = delete;
    ~task() {
        if (handle_) {
            handle_.destroy();
        }
    }

    struct promise_type {
        // ==========================
        // 这些东西就在 coroutine frame 里
        // ==========================
        TaskThread* current_thread = nullptr;
        uint64_t last_thread_id = 0;
        task get_return_object() {
            return task{
                handle_t::from_promise(*this)
            };
        }
        std::suspend_always initial_suspend() noexcept {
            return {};
        }

        std::suspend_always final_suspend() noexcept {
            return {};
        }

        void return_void() noexcept {}
        void unhandled_exception() {
            std::terminate();
        }
    };

    handle_t handle_;
};


struct SwitchTo {
    TaskThread* target;

    bool await_ready() const noexcept {
        return false;
    }

    template<typename Promise>
    void await_suspend(std::coroutine_handle<Promise> h) {
        static_assert(
            std::is_same_v<Promise, task::promise_type>
        );

        auto& promise = h.promise();

        LOG_DEBUG(
            "协程恢复前线程: {}",
            get_os_thread_id()
        );

        // 修改 coroutine frame 里的状态
        promise.last_thread_id = get_os_thread_id();
        promise.current_thread = target;

        auto* ctx = target->get_context();
        assert(ctx!=nullptr);
        ctx->sched->spawn(
            h,
            get_os_thread_id()
        );
    }

    void await_resume() const noexcept {
        LOG_DEBUG(
            "协程恢复后线程: {}",
            get_os_thread_id()
        );
    }
};
task foo(TaskThread* worker1, TaskThread* worker2) {

    LOG_DEBUG("A: {}", get_os_thread_id());

    co_await SwitchTo{worker1};

    LOG_DEBUG("B: {}", get_os_thread_id());

    co_await SwitchTo{worker2};

    LOG_DEBUG("C: {}", get_os_thread_id());

}
int main() {
    logger::init();
    init_running_context();
    auto a = foo(global_workers.CreateWorker(),global_workers.CreateWorker());
    get_running_context()->sched->spawn(a.handle_);

    while (true) {
        get_running_context()->sched->run();
    }
    return 0;
}
