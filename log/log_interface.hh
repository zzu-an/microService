/************************************************************************
 * 文件名：log_interface.h
 * 描述：
 *
 * 接口：
 *   - None
 ************************************************************************/
#pragma once

#include <string>

#include "log_producer.hh"
#include "log/format.hh"
#include <unordered_map>
#include <vector>
#include "timer/time_util.hh"
#include "argtype.hh"
#include <vector>
#include "byteSerialize.hh"

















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




#define JOINSTR(x,y) x #y

#define PATH_INFO(filename, line, func) \
	(std::string(get_filename(filename)) + ":" + std::to_string(line) + " " + (func))

//         for(auto arg:args){std::cout<< argTypeToString(arg.type) <<" ";}std::cout<<"\n";\


#define LOG_impl(level,file,line,func,fmt,...) \
	do{\
        int level_log = LogLevel_convert_int(level);\
        size_t now = 0; \
        uint64_t thread_id = get_thread_id(); \
        {"这里只负责储存类型";}\
		static auto format_id = LogFormat::instance()->get_format_id(fmt,##__VA_ARGS__);\
        std::vector<Arg> args = LogFormat::write_args(format_id,level_log,now,thread_id,line,file,func,##__VA_ARGS__); \
        uint32_t total= total_size_and_pack(args,format_id,level_log,now,thread_id,line,file,func,##__VA_ARGS__);\
        auto ptr = producer.q->apply_write(total); \
        char* data_ptr = ptr.data(); \
        if(data_ptr){ \
            Serializer::serialize(ptr,args); \
            producer.q->commit_write();\
        }\
	}while (0)
// std::cout<<fmt <<' '<< level_log << " "<<now << " "<<thread_id << " "<< file <<" "<< line<<" " << func <<std::endl;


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

#define LOG(...) \
LOG_INFO(FATAL,get_filename(__FILE__),__LINE__,__FUNCTION__,##__VA_ARGS__)


