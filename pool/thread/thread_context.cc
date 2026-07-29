#include "thread_context.hh"
#include "coro/executor/schedule.hh"
#include "event/looper.hh"

RuntimeContext::RuntimeContext(Acceptor* acceptor):timer_manager(TimerManager()) {
    looper = new Looper(acceptor);
    sched = new scheduler_t();
    thread_id = get_os_thread_id();

    sched->set_thread_id(thread_id);

    looper->init();
}

RuntimeContext::~RuntimeContext() {
    delete looper;
    delete sched;
}


