/************************************************************************
 * 文件名：thread.h
 * 描述：
 *
 * 接口：
 *   - None
 ************************************************************************/
#pragma once

#include <thread>
#include <iostream>
#include <sys/syscall.h>
#include <unistd.h>
#include <cstdint>


inline auto get_std_thread_tid() {
	return std::this_thread::get_id();
}


inline uint64_t get_os_thread_id() {
#if defined(__linux__)
	return static_cast<uint64_t>(syscall(SYS_gettid));
#elif defined(__APPLE__)
	uint64_t tid;
	pthread_threadid_np(nullptr, &tid);
	return tid;
#else
	return static_cast<uint64_t>(std::hash<std::thread::id>{}(std::this_thread::get_id()));
#endif
}

inline thread_local uint64_t __thread_id__ = get_os_thread_id();