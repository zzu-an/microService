#pragma once
#include <coroutine>
#include <cstdint>
#include <string>
#include <sys/epoll.h>

#include "../test/thread_impl.hh"

class Epoller;

/// 文件描述符的基类
class FdBase {
	// **************************常见事件的封装*******************************
	/// 监听可读
	static uint32_t get_enableRead_event(bool ET=true) {
		return EPOLLIN | EPOLLET;
	}
	/// 监听可写
	static uint32_t get_enableWrite_event(bool ET=true) {
		return EPOLLOUT | EPOLLET;
	}
	/// 监听读写
	static uint32_t get_enableReadWrite_event(bool ET=true) {
		return EPOLLIN | EPOLLOUT | EPOLLET;
	}
	/// 清除监听
	static uint32_t get_disable_event(bool ET=true) {
		return EPOLLET;
	}
	// *********************************************************
};


/// 对socket文件描述符的封装
class Channel : public FdBase {
public:
	enum State { Disconnected, Connecting, Connected, Disconnecting };
	struct SocketCfg {
		int port_;
		std::string ip_;
	};
	struct ReadAwaiter {
		static bool await_ready() noexcept {
			return false;
		}
		bool await_suspend(std::coroutine_handle<> h) {
			handle = h;
			return true;
		}
		void await_resume() {}
		std::coroutine_handle<> handle;
	};

	struct WriteAwaiter {
		static bool await_ready() noexcept {
			return false;
		}
		bool await_suspend(std::coroutine_handle<> h) {
			handle = h;
			return true;
		}
		void await_resume() {

		}

		std::coroutine_handle<> handle;
	};

	ReadAwaiter read() {
		return ReadAwaiter{};
	}

	WriteAwaiter write() {
		return WriteAwaiter{};
	}


public:
	uint32_t events_;	// epoll监听的事件
	uint32_t eventsRes_;// epoll_wait 返回的就绪事件
	State state_;		// 文件描述符的状态
	int fd_;			// 文件描述符
	void* content_;		// 上下文
	SocketCfg cfg_;		// channel的配置
};
