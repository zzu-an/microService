/************************************************************************
 * 文件名：coro_test.cpp
 * 描述：
 * 依赖文件：
 *   - None
 ************************************************************************/
#include "gtest/gtest.h"
#include "coro/future/future.hh"
#include "timer/time_util.hh"
/*
 * 手动恢复的future 一定要保证生命周期够长,否则协程帧可能被释放了
 */
using namespace coro;

future_t manual_future;
std::coroutine_handle<future_t::promise_type> manual_handle;
future_t manual_resume() {
	std::cout << "manual_resume ..." << std::endl;

	throw std::runtime_error("异常测试");
	co_yield no_sched_t;
	std::cout << "manual_resume successful" << std::endl;
	co_return;
}


future_t authenticate_user(const std::string& username) {
	std::cout << "Authenticating " << username << "..." << std::endl;
	co_yield sched_t;
	std::cout << "Authentication successful" << std::endl;
	co_return;
}
future_t load_user_data(int user_id) {
	std::cout << "Loading data for user " << user_id << "..." << std::endl;
	// co_yield sched_t;
	co_await async(authenticate_user("username")).join();
	// manual_future = manual_resume();
	// co_await async(manual_future).join();
	std::cout << "User data loaded" << std::endl;
	co_return;
}

// Step 3: Process request
future_t process_request(const std::string& request) {
	std::cout << "Processing request: " << request << std::endl;
	// co_yield sched_t;
	co_await async(load_user_data(123)).join();
	std::cout << "Request processed" << std::endl;
	co_return;
}

future_t handle_user_request(const std::string& username, int user_id, const std::string& request) {


	LOG<<"...1...";
	co_await async([](){LOG<<"平凡函数的调用";}).join();
	LOG<<"...2...";

	co_await async([&](){return process_request(request);}).join();

	std::cout << "All steps completed!" << std::endl;
	co_return;
}



TEST(coro,join) {
	auto req_future = handle_user_request("alice",123,"Get /data");
	req_future.resume();
	LOG<<"开始run";
	scheduler_t::instance().run();
	LOG<<"中间态";
	// if (manual_future.handle     && !manual_future.handle.done()) {
	// 	manual_future.handle.resume();
	// }
	LOG<<"完成";
}
#include "coro/sync/latch.hh"

// 加载配置 然后线程唤醒


future_t load_config(Event e,int id = 0) {
	LOG<<"[" <<id<<"]"<<"等待前,当前的线程："<< get_os_thread_id();
	co_await e;
	LOG<<"[" <<id<<"]"<<"等待后,当前的线程："<< get_os_thread_id();
	co_return;
}
#include <thread>
#include <chrono>

TEST(coro,concurrent_spawn) {
	Event e{};
	// 主线程负责加载配置
	std::thread p1([&]() {

		auto future = load_config(e,1);
		SLEEP_MS(10);
		future.resume();
		while (true) {
			SLEEP_MS(100);
			scheduler_t::instance().run();
			SLEEP_MS(400);
		}
	});

	std::thread p2([&]() {
		auto future = load_config(e,2);
		SLEEP_MS(20);
		future.resume();
		while (true) {
			SLEEP_MS(200);
			scheduler_t::instance().run();
			SLEEP_MS(2000);
		}
	});

	std::thread p3([&]() {
		auto future = load_config(e,3);
		SLEEP_MS(30);
		future.resume();
		while (true) {
			SLEEP_MS(300);
			scheduler_t::instance().run();
		}
	});
	// sleep(1);
	SLEEP_MS(1000);
	e.set();
	LOG<<"完成";
	while (true){}
}



TEST(coro,concurrent_spawn1) {
	Event e{};
	// 主线程负责加载配置
	std::thread p1([&]() {

		auto future = load_config(e,1);
		SLEEP_MS(10);
		future.resume();
		while (true) {

			scheduler_t::instance().run();

		}
	});

	std::thread p2([&]() {
		auto future = load_config(e,2);

		future.resume();
		while (true) {

			scheduler_t::instance().run();

		}
	});

	std::thread p3([&]() {
		auto future = load_config(e,3);

		future.resume();
		while (true) {

			scheduler_t::instance().run();
		}
	});
	e.set();
	LOG<<"完成";
	while (true){}
}