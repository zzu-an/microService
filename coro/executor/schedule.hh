/************************************************************************
 * 文件名：schedule.h
 * 描述：
 *
 * 接口：
 *   - None
 ************************************************************************/
#pragma once
#include <coroutine>
#include <queue>
#include <stdexcept>
#include <utility>

#include "util/lock_free_queue.hh"
#include "util/thread_impl.hh"

#include <atomic>

class Spinlock {
    std::atomic_flag flag = ATOMIC_FLAG_INIT; // 初始化为未锁定状态
public:
    void lock() {
        while (flag.test_and_set(std::memory_order_acquire)) {
            // 自旋等待，直到获取锁成功
        }
    }

    void unlock() {
        flag.clear(std::memory_order_release);
    }
};

/*
 * 调度器
 */


// FIXME:后面我要把所有  含有本地变量的基本都删去 ,能少含有 就少含有  会导致 生命周期问题


namespace coro {
struct scheduler_t {
	std::queue<std::coroutine_handle<>> queue_;
	MpscQueue<std::coroutine_handle<>> concurrent_queue_;
private:
	void spawn_concurrent(std::coroutine_handle<> handle) {
		if (handle && !handle.done()) {
			// SLOG<<"[多线程]加入句柄"<<handle.address() << "在调度器中";
			concurrent_queue_.push(handle);
		}
	}
	void spawn_exclusive(std::coroutine_handle<> handle) {
		if (handle && !handle.done()) {
			// SLOG<<"[单线程]加入句柄"<<handle.address() << "在调度器中";
			queue_.push(handle);
		}
	}
public:
	void spawn(std::coroutine_handle<> handle) {
		spawn_exclusive(handle);
	}
	void spawn(std::coroutine_handle<> handle,uint64_t os_thread_id) {
		if (os_thread_id == os_thread_id_) {
			spawn(handle);
		}else {
		    // std::cout << "异步调用了"<<get_os_thread_id() <<" "<< os_thread_id <<" " << os_thread_id_ <<std::endl;
			spawn_concurrent(handle);
		}
	}


	void flush() {
		concurrent_queue_.drain_all([this](std::coroutine_handle<> h) {
			// SLOG<<"当前加入的句柄是:"<<h.address();
			queue_.push(h);
		});
	}

	void run() {
		flush();
		while (!queue_.empty()) {
			auto handle = queue_.front();
			// SLOG<<"当前的队列大小:"<<queue_.size()<<", 当前需要恢复的handle是:"<<handle.address();
			queue_.pop();
			if (handle && !handle.done()) {
				handle.resume();
			}
		}
	}

	void clear() {
		while (!queue_.empty()) {
			// BUG:这里没有对resume进行释放 可能导致内存泄漏
			queue_.pop();
		}
	}

	/*
	 * 单线程的调度器 必须是线程本地变量
	 */

    void set_thread_id(uint64_t tid) {
	    os_thread_id_ = tid;
	}

    uint64_t os_thread_id_;
};

// // 自动加入调度器 然后被调度
// struct auto_sched_t {};
// // 不加入调度器 需要手动resume
// struct manual_sched_t{};
// inline static constexpr auto_sched_t sched_t{};
// inline static constexpr manual_sched_t no_sched_t{};


}

