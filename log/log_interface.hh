/************************************************************************
 * 文件名：log_interface.h
 * 描述：
 *
 * 接口：
 *   - None
 ************************************************************************/
#pragma once

#include <cerrno>
#include <string>
#include <unistd.h>

#include "log_producer.hh"
#include "format.hh"
#include <unordered_map>
#include <vector>
#include "timer/time_util.hh"
#include "argtype.hh"
#include <vector>
#include "byteSerialize.hh"
#include "log_consumer.hh"

inline static int FilterLogLevel = LogLevel_convert_int(LogLevel::INFO);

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
        if (level_log < FilterLogLevel) break;\
        uint64_t now = 0; \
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


/// BUG: 日志过大  日志自旋次数限制
namespace logger {
    inline std::atomic<bool> running{false};
    inline std::thread t;

    inline void init() {
        if (running.exchange(true)) return;

        t = std::thread([]() {
            std::vector<SpscByteQueue<>*> active_queues;
            std::string output_batch;
            output_batch.reserve(256 * 1024);

            const auto flush_batch = [&output_batch]() {
                const char* data = output_batch.data();
                size_t remaining = output_batch.size();
                while (remaining > 0) {
                    const ssize_t n = ::write(STDOUT_FILENO, data, remaining);
                    if (n > 0) {
                        data += n;
                        remaining -= static_cast<size_t>(n);
                        continue;
                    }
                    if (n < 0 && errno == EINTR) continue;
                    break;
                }
                output_batch.clear();
            };

            const auto drain_queues = [&active_queues, &output_batch]() {
                for (auto* q : active_queues) {
                    if (!q) continue;
                    LoggerConsumer::pop(q, [&output_batch](const char* ptr, uint32_t len) {
                        LoggerConsumer::append_log(ptr, len, output_batch);
                    });
                }
            };

            while (running.load(std::memory_order_acquire)) {
                if (GlogalQueue<>::_new_thread_flag.exchange(false, std::memory_order_acq_rel)) {
                    active_queues = GlogalQueue<>::log_queue;
                }

                drain_queues();
                if (!output_batch.empty()) flush_batch();

                std::this_thread::sleep_for(std::chrono::microseconds(100));
            }

            // 退出前最后 flush 一遍
            drain_queues();
            if (!output_batch.empty()) flush_batch();
        });
    }

    inline void stop() {
        running.store(false, std::memory_order_release);

        if (t.joinable()) {
            t.join();
        }
    }

    // 静态析构守护：确保进程退出时线程被 join，防止 terminate
    struct LoggerGuard {
        ~LoggerGuard() { stop(); }
    };
    inline LoggerGuard guard;
}
