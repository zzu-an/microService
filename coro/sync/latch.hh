/************************************************************************
 * 文件名：latch.h
 * 描述：
 *
 * 接口：
 *   - None
 ************************************************************************/
#pragma once
#include <atomic>
#include <coroutine>
#include <functional>

#include "coro/executor/schedule.hh"

// struct Event {
// public:
// 	Event() : awaiter_head(nullptr) {}
//
// 	// 协程 实现
// 	struct Awaiter_impl {
// 		explicit Awaiter_impl(Event& event,coro::scheduler_t* exec):m_event(event),exec(exec){};
//
// 		bool await_ready() {
// 			return m_event.is_set();
// 		};
// 		bool await_suspend(std::coroutine_handle<> h) {
// 			// 等待之前的准备工作
// 			const void* const oldEvent = &m_event;
// 			m_handle = h;
// 			// m_event（不会改变）,可以直接全局共享 （省去同步过程）
// 			// 但是awaiter_head不一定啊，所以需要acquire
// 			void* oldValue = m_event.awaiter_head.load(std::memory_order_acquire);
//
// 			/*
// 			 * 循环在做的：
// 				m_next = m_event.awaiter_head;
// 				m_event.awaiter_head = this;
// 			 */
// 			do {
// 				if (oldValue==oldEvent)return false;
// 				m_next = static_cast<Awaiter_impl *>(oldValue);
// 			}while (!m_event.awaiter_head.compare_exchange_weak(oldValue,this,std::memory_order_acq_rel));
// 			// 这里涉及读取 当前 表头是谁,所以 需要加 acquire
// 			// 这里m_next的写入 需要全局共享 所以 需要加一个release
//
// 			return true;
//
// 		};
// 		void await_resume(){}
//
//
// 		Event& m_event; // 储存事件
// 		std::coroutine_handle<> m_handle; // 协程句柄
// 		coro::scheduler_t* exec;
// 		Awaiter_impl* m_next{};
// 	};
//
// 	Awaiter_impl operator co_await(){
// 		return Awaiter_impl{*this,&coro::scheduler_t::instance()};
// 	};
//
// 	void set(const std::function<void(std::coroutine_handle<>,coro::scheduler_t*)>& fn) {
// 		// 表示事件被完成
// 		void* old_value = awaiter_head.exchange(this,std::memory_order_acq_rel);
// 		// 置awaiter_head为this表示被完成了，Acquire保证读到别人写的，Release保证自己写入 别人看得见
//
// 		// 由于前面的release已经同步了 所有的写入 所以读不需要acquire了
// 		// 由于这里的写 是局部写；不要求同步 所以写也不需要release
//
// 		if (old_value == this)return;
// 		auto* awaiter_node = static_cast<Awaiter_impl*> (old_value);
// 		while (awaiter_node != nullptr) {
// 			auto* next = awaiter_node->m_next;
// 			fn(awaiter_node->m_handle,awaiter_node->exec);
// 			awaiter_node = next; // next必须提前读 否则会出现 use after free 问题
// 		}
// 	}
//
// 	// Awaiter_impl通过Event知道是完成状态
// 	bool is_set() {
// 		return awaiter_head.load(std::memory_order_acquire)==this;
// 	}
//
// private:
// 	// 无需要通知的事件 就是 nullptr;事件需要被通知（时间完成） 就是this;事件是个列表 记录需要通知的事件 就是Awaiter_impl
// 	std::atomic<void*> awaiter_head;
// };


struct Event{

	struct State {
		// 因为 State我会用shared_ptr封装 所以可以copy move,this不变
		/*
		 * nullptr: 无需通知
		 * this: 完成
		 * awaiter: 需要通知
		 */
		std::atomic<void*> head;
	};

	struct Awaiter {
		// 这里不推荐把Event存在里面
		explicit Awaiter(std::shared_ptr<State> state)
			:state_(std::move(state)),exec(&scheduler_t::instance()){}; // 这里参数值传递已经拷贝一次了 所以必须move

		bool await_ready() const{
			return is_set();
		}

		bool await_suspend(std::coroutine_handle<> h) {
			handle = h;
			void* old = state_->head.load(std::memory_order_acquire);// 内存屏障
			do {
				if (old==state_.get())return false;
				next = static_cast<Awaiter *>(old);
			}while (!state_->head.compare_exchange_weak(
				old,
				this,
				std::memory_order_acq_rel // 内存屏障 + 同时set需要同步 所以这里需要release
			));
			return true;
		}

		void await_resume(){}

		[[nodiscard]] bool is_set() const {
			return state_->head.load(std::memory_order::relaxed) == state_.get();
		}

	private:
		std::shared_ptr<State> state_;
		std::coroutine_handle<> handle; // 保存当前协程句柄
		Awaiter* next{nullptr};
		friend struct Event;
		scheduler_t* exec;
	};

	Awaiter operator co_await(){
		return Awaiter{state_};
	}

	void set() {
		void* old = state_->head.exchange(
			state_.get(),
			std::memory_order_acq_rel
		);

		if (old == state_.get())
			return;

		auto* node = static_cast<Awaiter*>(old);
		while (node) {
			auto* next = node->next;
			node->exec->spawn(node->handle, scheduler_t::os_thread_id_);
			node = next;
		}
	}

	Event():state_(std::make_shared<State>()) {}

	// 可以 copy
	Event(const Event&) = default;
	Event& operator=(const Event&) = default;

	// 可以 move
	Event(Event&&) noexcept = default;
	Event& operator=(Event&&) noexcept = default;
private:
	std::shared_ptr<State> state_;
};