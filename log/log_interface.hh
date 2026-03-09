/************************************************************************
 * 文件名：log_interface.h
 * 描述：
 *
 * 接口：
 *   - None
 ************************************************************************/
#pragma once
#include "log/logger.hh"
#include "log/format.hh"

inline constexpr const char* get_filename(const char* path) {
	// 找最后一个 '/' 或 '\'
	const char* p = path;
	const char* last_slash = nullptr;
	while (*p) {
		if (*p == '/' || *p == '\\') {
			last_slash = p;
		}
		++p;
	}
	return last_slash ? last_slash + 1 : path;
}


enum LogLevel {
	TRACE,// 打印变量 print场景
	DEBUG,// 跟踪状态 一些状态 执行情况
	INFO,// 重要信息 关键业务强调+业务信息
	WARN,// 潜在问题 配置问题,可恢复
	ERROR,// 功能失败 数据库连接失败
	FATAL,// 致命问题 内存耗尽
};

#define JOINSTR(x,y) x #y

#define PATH_INFO(filename, line, func) \
	(std::string(get_filename(filename)) + ":" + std::to_string(line) + " " + (func))


#define LOG_impl(level,file,line,func,fmt,...) \
	do{\
		static auto path_info = PATH_INFO(file,line,func);\
		auto now = GetChinaTime(); \
		Logger::instance().WriteLogImpl(now,#level,std::to_string(GetThreadId()).c_str(),path_info,FMT_STRING(fmt),##__VA_ARGS__);\
	}while (0)



#define LOG_DEBUG(...) \
	LOG_impl(DEBUG,get_filename(__FILE__),__LINE__,__FUNCTION__,##__VA_ARGS__)

#define LOG_TRACE(...) \
	LOG_impl(TRACE,get_filename(__FILE__),__LINE__,__FUNCTION__,##__VA_ARGS__)

#define LOG_INFO(...) \
	LOG_impl(INFO,get_filename(__FILE__),__LINE__,__FUNCTION__,##__VA_ARGS__)

#define LOG_WARN(...) \
	LOG_impl(WARN,get_filename(__FILE__),__LINE__,__FUNCTION__,##__VA_ARGS__)

#define LOG_ERROR(...) \
	LOG_impl(ERROR,get_filename(__FILE__),__LINE__,__FUNCTION__,##__VA_ARGS__)

#define LOG_FATAL(...) \
	LOG_impl(FATAL,get_filename(__FILE__),__LINE__,__FUNCTION__,##__VA_ARGS__)