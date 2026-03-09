/************************************************************************
 * 文件名：lock_free_queue.cpp
 * 描述：
 * 依赖文件：
 *   - None
 ************************************************************************/
#include "gtest/gtest.h"
#include "log/log_single_thread.h"
#include "util/lock_free_queue.hh"
#include "coro/future/future.hh"


struct IntrusiveNode {
	std::string name;
	int age;

	[[nodiscard]] std::string tostring() const {
		std::ostringstream oss;
		oss<<"IntrusiveNode{" << "name: " <<name <<",age: "<<age <<"}";
		return oss.str();
	}
};





TEST(MPSC,single_thread) {
	MpscQueue<IntrusiveNode> q;
	q.push(IntrusiveNode{"a",1});
	q.push(IntrusiveNode{"b",2});
	q.push(IntrusiveNode{"c",3});
	while (true) {
		IntrusiveNode t{};
		if (!q.pop(t)) break;
		LOG<< t.tostring();
	}
	q.push(IntrusiveNode{"b",2});
	q.push(IntrusiveNode{"c",3});
	while (true) {
		IntrusiveNode t{};
		if (!q.pop(t)) break;
		LOG<< t.tostring();
	}
	LOG<<"遍历结束";
}

TEST(MPSC,drain_all) {
	MpscQueue<IntrusiveNode> q;
	q.push(IntrusiveNode{"a",1});
	q.push(IntrusiveNode{"b",2});
	q.push(IntrusiveNode{"c",3});
	LOG<<"===================";
	q.drain_all([&](IntrusiveNode& node){node.age+=10;LOG<<(node.tostring());});
	LOG<<"===================";
	while (true) {
		IntrusiveNode t{};
		if (!q.pop(t)) break;
		LOG<< t.tostring();
	}
	LOG<<"遍历结束";
}

TEST(MPSC,drain_push) {
	MpscQueue<IntrusiveNode> q;
	q.push(IntrusiveNode{"a",1});
	q.push(IntrusiveNode{"b",2});
	q.push(IntrusiveNode{"c",3});
	LOG<<q.size_<<"===================";
	q.drain_all([&](IntrusiveNode& node){node.age+=10;LOG<<(node.tostring());});
	LOG<<q.size_<<"===================";
	auto eee = IntrusiveNode{"c3",4};
	auto eee1 = IntrusiveNode{"c3",4};
	q.push(eee);
	q.push(eee1);
	LOG<<q.size_<<"===================";
	q.drain_all([&](IntrusiveNode& node){node.age+=10;LOG<<(node.tostring());});
}






coro::future_t stall() {
	LOG<<"开始等待";
	co_yield coro::no_sched_t;
	LOG<<"唤醒";
	co_return;
}


TEST(MPSC,coro) {
	MpscQueue<std::coroutine_handle<>> q;

	std::thread p2([&]() {
		auto a = stall();
		a.resume();

		q.push(a.handle);
		coro::scheduler_t::instance().run();
		while (true){}
	});
	std::thread p1([&]() {
		auto a = stall();
		a.resume();
		q.push(a.handle);
		coro::scheduler_t::instance().run();
		while (true){}

	});
	p1.detach();
	p2.detach();
	sleep(10);
	while (true) {
		std::coroutine_handle<> h;
		if (q.pop(h)) {
			if (h && !h.done()) {
				h.resume();
				LOG<<"协程遍历";
			}else {
				LOG<<"不存在，或者是已完成";
			}
		}else {
			break;
		}
	}
	LOG<<"遍历结束";

	while (true){}
}

