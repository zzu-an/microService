/************************************************************************
 * 文件名：channel.h
 * 描述：
 *
 * 接口：
 *   - None
 ************************************************************************/
#pragma once
#include "../future.hh"

namespace  coro {
/************************************* 协程管道通信：没卵用 **********************************/
template<typename T>
class channel_t {
	using data_t = std::optional<T>;

	struct read_await_t;
	struct write_await_t;

	size_t cap_{0};
	std::queue<T> async_caches; // 异步缓存
	std::queue<T> sync_caches; // 同步缓存
	bool closed_{false};
	std::queue<std::coroutine_handle<>> readers_;
	std::queue<std::coroutine_handle<>> writers_;

public:
	channel_t(const channel_t& other)=delete;
	channel_t& operator=(channel_t& other)=delete;
	channel_t(const channel_t&& other) = delete;
	channel_t& operator=(channel_t&& other)=delete;

	channel_t(int cap=0):cap_(cap){}

	size_t size() {
		return async_caches.size();
	}

	size_t capacity() {
		return cap_;
	}

	bool is_closed() {
		return closed_;
	}

	void close() {
		// TODO:
		throw std::runtime_error("没实现");
	}

	read_await_t read();
	write_await_t write(T data);
};

template<typename T>
struct channel_t<T>::read_await_t{
	explicit read_await_t(channel_t* chan):channel(chan){}
	bool await_ready() const noexcept {
		// 缓存区数据不为空 直接就绪；管道被关闭 也直接就绪
		return !channel->async_caches.empty() || !channel->sync_caches.empty() || channel->is_closed();
	}

	void await_suspend(std::coroutine_handle<> handle)noexcept {
		channel->readers_.push(handle);
	}

	// NOTE:这个方法有点取巧 如果多线程 不可行
	data_t await_resume() noexcept {
		data_t temp_data{std::nullopt};
		if (!channel->sync_caches.empty()) {
			temp_data = channel->sync_caches.front();
			channel->sync_caches.pop();
			channel->async_caches.push(temp_data);
			wake_up_writer();
		}
		if (!channel->async_caches.empty()) {
			temp_data = channel->async_caches.front();
			channel->async_caches.pop();
		}
		return temp_data;
	}

	void wake_up_writer() {
		if (!channel->writers_.empty()) {
			auto writer = channel->writers_.front();
			channel->writers_.pop();
			if (writer && !writer.done()) {
				scheduler_t::instance().spawn(writer);
			}
		}
	}

private:
	channel_t* channel = nullptr;
};

template<typename T>
struct channel_t<T>::write_await_t{
	explicit write_await_t(channel_t* chan,T data):channel(chan),data_(data){}
	bool await_ready() const noexcept {
		if (channel->is_closed()) {
			return true;
		}
		if (channel->cap_==0) {
			// 同步读 必须读者就绪,否则写阻塞
			return !channel->readers_.empty();
		}
		return channel->size() < channel->cap_;
	}

	void await_suspend(std::coroutine_handle<> handle)noexcept {
		channel->sync_caches.push(data_);
		is_waked = true;
		channel->writers_.push(handle);
	}

	bool await_resume() noexcept {
		// 如果管道被关闭 不能写入
		if (channel->is_closed())return false;
		if (is_waked)return true;// 数据已经被写入了
		// 此时一定是 (channel->size() < channel->cap_ || 读者就绪)的情况
		if (channel->capacity() == 0) {
			channel->sync_caches.push(data_);
		}else {
			channel->async_caches.push(data_);
		}
		wake_up_reader();
		return true;
	}

	void wake_up_reader() {
		if (!channel->readers_.empty()) {
			auto reader = channel->readers_.front();
			channel->readers_.pop();
			if (reader && !reader.done()) {
				scheduler_t::instance().spawn(reader);
			}
		}
	}

private:
	T data_;
	channel_t* channel = nullptr;
	bool is_waked{false};// 记录await_resume的执行有没有经过await_suspend;
};

template<typename T>
typename channel_t<T>::read_await_t channel_t<T>::read() {
	return read_wait_t(this);
}

template<typename T>
typename channel_t<T>::write_await_t channel_t<T>::write(T data) {
	return write_wait_t(this, data);
}
/****************************************************************************************/
}



