#pragma once
#include <chrono>
#include <cstdint>

#include "mpsc_queue.hh"
#include "ring_buffer.hh"
#include "util/thread_impl.hh"
#include "timer/time_util.hh"

/*
 * 目前不支持多队列：因为buffer的实现 导致无法处理并发buffer的问题 后期处理吧
 * 并发buffer还要处理 协程唤醒问题
 */

inline static uint64_t GetThreadId() {
	thread_local uint64_t thread_id = get_os_thread_id();
	return thread_id;
}

class Logger {
public:
	class LoggerProducerImpl;
	class LoggerConsumerImpl;

	Logger(){
	};
	~Logger(){};
	static Logger& instance();
	// 这是迫不得已的单例 线程单例
	static LoggerProducerImpl& GetProducerObject();

	static LoggerConsumerImpl& GetConsumerObject();

	template<class ... Args>
	void WriteLogImpl(
		std::tm now,
		const char* level,
		const char* trace_id,
		const std::string& path_info,
		fmt::format_string<Args...> fmt,
		Args ... args);

	void ReadLogImpl();
private:
	std::atomic<bool> st{false};
};



class Logger::LoggerProducerImpl {
public:
	explicit LoggerProducerImpl():ring_buffer_(RingBuffer(new char[BUFFER_SIZE])){
	}

	/*
	 * 队列索引
	 * -1：失败
	 * >0 索引
	 */
	int RegisterLogQueue(MpscQueue<PageInfo>* queue = nullptr) {
		page_queue_ = queue;
	}

	bool setLogQueue(MpscQueue<PageInfo>* queue = nullptr) {

	}

	int getLogQueue() {

	}

	/******************************************* 写入 *******************************************/
	// NOTE: 需要先判断是否需要扩容
	template<typename... Args>
	void write(
		uint32_t size,
		fmt::format_string<Args...> fmt,
		Args&&... args
	) {
		auto& page = ring_buffer_.GetCurrentPage();
		auto res = fmt::format_to_n(
			page.data(),
			size,
			fmt,
			std::forward<Args>(args)...
		);
		page.append(static_cast<uint32_t>(res.size));
	}

	template<typename... Args>
	void write(
		uint32_t size,
		fmt::runtime_format_string<char> fmt,
		Args&&... args
	) {
		auto& page = ring_buffer_.GetCurrentPage();
		auto res = fmt::format_to_n(
			page.data(),
			size,
			fmt,
			std::forward<Args>(args)...
		);
		page.append(static_cast<uint32_t>(res.size));
	}



	bool allocate(uint32_t size) {
		auto& current_page = ring_buffer_.GetCurrentPage();
		if (size>current_page.free_size()) {
			flush(current_page);
			char* new_page = ring_buffer_.NextBlock();
			if (!new_page) return false;
			current_page = PageInfo(new_page);
		}
		return true;
	}

	void flush(const PageInfo &page) {
		page_queue_->push_msg(page);
	}
private:
	RingBuffer ring_buffer_;
	MpscQueue<PageInfo>* page_queue_;// 不拥有所有权
};

class Logger::LoggerConsumerImpl {

	static

	// Note：pop_msg一直实现同步了
	void read() {

	}
};


namespace log_ctx {
	inline thread_local const char* tls_event = nullptr;
	inline thread_local Logger::LoggerProducerImpl logger_impl_;
}

// 日志单例
static Logger& instance() {
	static Logger logger;
	return logger;
}
// 这是迫不得已的单例 线程单例
static Logger::LoggerProducerImpl& GetProducerObject() {
	return log_ctx::logger_impl_;
}
// 消费者 全局单例
static Logger::LoggerConsumerImpl& GetConsumerObject() {

}

class EventScope {
public:
	explicit EventScope(const char* event) noexcept
		: prev_(log_ctx::tls_event)
	{
		log_ctx::tls_event = event;
	}

	~EventScope() noexcept {
		log_ctx::tls_event = prev_;
	}

private:
	const char* prev_;
};

template<class ... Args>
void Logger::WriteLogImpl(
	std::tm now,
	const char* level,
	const char* trace_id,
	const std::string& path_info,
	fmt::format_string<Args...> fmt,
	Args ... args) {
	// 先判断原数据长度
	auto meta_size = fmt::formatted_size(fmt::runtime("[{}|{:>5.5}|{:>8.8}|{}|{}]"),now,level,trace_id,log_ctx::tls_event,path_info);
	auto data_size = fmt::formatted_size(fmt,std::forward<Args>(args)...);
	auto& buffer = GetProducerObject();
	if (buffer.allocate(meta_size + data_size+1)) {
		buffer.write(meta_size,fmt::runtime("[{}|{:>5.5}|{:>8.8}|{}]"),now,level,trace_id,path_info);
		buffer.write(data_size,fmt,std::forward<Args>(args)...);
		buffer.write(1,"\n");
	}
}

// void Logger::ReadLogImpl() {
// 	static_assert(false);
// };


