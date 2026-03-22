/*
desc: 关于时间的模块
*/
#pragma once

#include <cstdint>
#include <ctime>
#include <sstream>
#include <string>
#include <iomanip>

struct TimeFmt{
    uint16_t year;
    uint8_t month;
    uint8_t day;
    uint8_t hour;
    uint8_t minute;
    uint8_t second;
    uint16_t millisecond;

    explicit operator std::string() const{
        std::ostringstream oss;
        oss << year << "-"
            << std::setw(2) << std::setfill('0') << static_cast<int>(month) << "-"
            << std::setw(2) << std::setfill('0') << static_cast<int>(day) << " "
            << std::setw(2) << std::setfill('0') << static_cast<int>(hour) << ":"
            << std::setw(2) << std::setfill('0') << static_cast<int>(minute) << ":"
            << std::setw(2) << std::setfill('0') << static_cast<int>(second) << "."
            << std::setw(3) << std::setfill('0') << millisecond;
        return oss.str();
    }
};

inline std::time_t GetCurrentTime(){
    return std::time(nullptr);
}

inline TimeFmt GetTimeFmtFromMs(uint64_t ms) {
    TimeFmt t;
    std::time_t seconds = static_cast<std::time_t>(ms / 1000);
    // 转换为中国时间 (UTC+8)
    seconds += 8 * 3600;
    t.millisecond = static_cast<uint16_t>(ms % 1000);

    tm tm_time;
    gmtime_r(&seconds, &tm_time);

    t.year   = static_cast<uint16_t>(tm_time.tm_year + 1900);
    t.month  = static_cast<uint8_t>(tm_time.tm_mon + 1);
    t.day    = static_cast<uint8_t>(tm_time.tm_mday);
    t.hour   = static_cast<uint8_t>(tm_time.tm_hour);
    t.minute = static_cast<uint8_t>(tm_time.tm_min);
    t.second = static_cast<uint8_t>(tm_time.tm_sec);

    return t;
}

inline TimeFmt GetTimeFmtFromSecond(std::time_t timer){
    // 转换为中国时间 (UTC+8)
    timer += 8 * 3600;
    tm tm_time;  
    gmtime_r(&timer, &tm_time);
    
    TimeFmt t;
    t.year   = static_cast<uint16_t>(tm_time.tm_year+1900);
    t.month  = static_cast<uint8_t>(tm_time.tm_mon + 1);
    t.day    = static_cast<uint8_t>(tm_time.tm_mday);
    t.hour   = static_cast<uint8_t>(tm_time.tm_hour);
    t.minute = static_cast<uint8_t>(tm_time.tm_min);
    t.second = static_cast<uint8_t>(tm_time.tm_sec);
    return t;
}


//
// inline auto GetChinaTime() {
//     // 1️⃣ 获取当前系统时间点（UTC）
//     auto now = std::chrono::time_point_cast<std::chrono::milliseconds>(
//                    std::chrono::system_clock::now());
//
//     // 2️⃣ 转成 time_t（秒级）
//     auto t = std::chrono::system_clock::to_time_t(now);
//
//     // 3️⃣ 获取毫秒
//     auto ms = now.time_since_epoch() % std::chrono::seconds(1);
//
//     // 4️⃣ 转成本地时间（这里手动加 8 小时转换中国时间）
//     std::tm tm_cn{};
//     gmtime_r(&t, &tm_cn);  // 获取 UTC
//     tm_cn.tm_hour += 8;     // 中国时区 +8
//     std::mktime(&tm_cn);    // 归一化（处理跨日）
//     return tm_cn;
// }

#define SLEEP_MS(duration) std::this_thread::sleep_for(std::chrono::milliseconds(duration));


#include <atomic>
#include <cstdint>

inline static std::atomic<uint64_t> g_now_ms{0};
#include <chrono>

inline uint64_t now_ms_real() {
    using namespace std::chrono;
    return duration_cast<milliseconds>(
        system_clock::now().time_since_epoch()
    ).count();
}

#include <thread>

inline void start_time_updater() {
    std::thread([] {
        using clock = std::chrono::steady_clock;
        auto next = clock::now();

        while (true) {
            g_now_ms.store(now_ms_real(), std::memory_order_relaxed);

            next += std::chrono::milliseconds(1);
            std::this_thread::sleep_until(next);
        }
    }).detach();
}

inline uint64_t now_ms() {
    return g_now_ms.load(std::memory_order_relaxed);
}

