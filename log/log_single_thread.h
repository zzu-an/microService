/************************************************************************
 * 文件名：log_single_thread.h
 * 描述：
 *
 * 接口：
 *   - None
 ************************************************************************/
/************************************************************************
 * 文件名：log_single_thread.h
 * 描述：
 *
 * 接口：
 *   - None
 ************************************************************************/
#pragma once
#include <fstream>
#include <iostream>
#include <sstream>
#include <string>

#include "LogCfg.hh"

static std::ofstream log_file("/home/an/worksp/microservice/debug.log", std::ios::trunc);

class LoggerSingle {
public:
	LogLevel level_;
	std::string file_;
	std::string function_;
	int line_;
	inline static LogLevel filter_level_= LogLevel::DEBUG;

	inline static std::ostream* out = &std::cout;
	// static std::ostream* out;
	std::ostringstream oss;

	LoggerSingle(const LogLevel level, const std::string& file, const std::string& function, int line)
		: level_(level), file_(file), function_(function), line_(line) {
		oss<<"[" << getLevelString()<<"]"<< " [" << file_ << ":" << line_ << " "<< function_ <<"] ";
	}

	~LoggerSingle() {
		// 这里可以根据 level_ 决定输出到哪个流，这里统一用 cout 演示
		if (level_ < filter_level_)return;
		if (flag) {
			(*out) << oss.str();
		} else {
			(*out) << oss.str() << std::endl;
		}
		// 注意：这里不能直接输出内容，因为内容是通过 << 临时存储的
		// 我们需要一个缓冲流
	}

	const char* getLevelString() const {
		switch (level_) {
			case LogLevel::DEBUG: return "DEBUG";
			case LogLevel::INFO: return " INFO";
			default: return "UNKNOWN";
		}
	}


	template<typename T>
	LoggerSingle& operator<<(const T& value) {
		// 将数据写入内部的 stringstream 缓冲区
		// 这里为了简化演示，直接输出（实际项目中建议用 stringstream 缓冲）
		// 实际项目中：buffer_ << value;
		oss << value;
		return *this;
	}

	LoggerSingle& operator<<(std::ostream& (*manip)(std::ostream&)) {
		// 实际项目中：manip(buffer_); 然后在这里触发真正的输出
		flag = true;
		manip(oss);
		return *this;
	}
	bool flag = false;
};

inline std::string getFileName(std::string_view path) {
	auto pos = path.find_last_of("/\\");
	return std::string((pos == std::string_view::npos) ? path : path.substr(pos + 1));
}
// #define LOG_IMPL(level) LoggerSingle(level, __FILE__, __FUNCTION__, __LINE__)

#define SLOG_IMPL(level) LoggerSingle(level, getFileName(__FILE__), __FUNCTION__, __LINE__)
#define SLOG_DEBUG SLOG_IMPL(LogLevel::DEBUG)
#define SLOG SLOG_IMPL(LogLevel::INFO)
