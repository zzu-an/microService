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
struct FormatMeta {
    std::string first{};
    std::vector<ArgType> second{};

    FormatMeta() : first(), second() {}

    FormatMeta(const std::string &first, const std::vector<ArgType> &second)
        : first(first),
          second(second) {
    }
    // 判断主键是否相同
    bool operator==(const FormatMeta &other) const {

        if (other.second.size() != second.size() || first != other.first) {
            return false;
        }
        for (int i=second.size()-1;i>=0;i--) {
            if (other.second[i]!=second[i]) {
                return false;
            }
        }
        return true;
    }

    static size_t hash_vec(const std::vector<ArgType>& vec) {
        size_t hash = 0;
        for (ArgType v:vec) {
            hash ^= static_cast<size_t>(v);
            hash *= 0x9e370001;
        }
        return hash;
    }
    // hash函数
    size_t operator()(const FormatMeta& key) const {
        auto key1 = std::hash<std::string>{}(first);
        auto key2 = hash_vec(second);

        return key1 ^(key2 << 1);
    }

    [[nodiscard]] std::string to_string() const {
        std::string res = "{";
        for (const auto v:second) {
            res += std::string(argTypeToString(v)) + ",";
        }
        res +="}";
        return "Meta{" + first +","+res +"}";
    }
};

class LogFormat {
    inline static int count = 0;
    inline static std::mutex mtx{};
    inline static std::unordered_map<FormatMeta,int,FormatMeta> q{};// 防止重复注册

public:
    inline static std::vector<FormatMeta> vec_format{};// 元数据
    static LogFormat* instance() {
        static LogFormat fmt{};
        return &fmt;
    }

    template<typename ... Args>
    static size_t get_format_id(const char* fmt,Args... args) {
        FormatMeta t;
        t.first = fmt;
        if constexpr (sizeof...(args) > 0) {
            t.second = {make_arg(args).type...};
        }
        std::lock_guard lck(mtx);

        if (!q.contains(t)) {
            // 新的类型
            q[t] = count++;
            vec_format.push_back({std::string(fmt),t.second});
        }
        return q[t];
    }
    template<typename ... Args>
    static std::vector<Arg> write_args(Args... args) {
        return {make_arg(args)...};
    }

};



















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
        size_t now = static_cast<size_t>(now_ms()); \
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


