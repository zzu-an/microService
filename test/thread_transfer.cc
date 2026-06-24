#include "gtest/gtest.h"
#include "log/log_single_thread.h"
#include "timer/time_util.hh"
TEST(multi_thread,sync) {
	std::atomic<int> b{0};
	std::atomic<bool> flag{false};
	std::unique_ptr<int> a(new int(1));
	std::thread t1([&](){
		while (true) {
			// SLEEP_MS(2);
			flag.store(true,std::memory_order_acquire);
			b.fetch_add(1,std::memory_order_relaxed);
			++*a ;
			flag.store(false,std::memory_order_release);
		}
		SLOG<<"线程1结束";
	});
	// SLEEP_MS(1);
	while (true) {
		// SLEEP_MS(2);
		if (flag.load(std::memory_order_relaxed)) {
			exit(-2);
		}
		b.fetch_add(1,std::memory_order_relaxed);
		--*a ;
		if (!(*a>-1 && *a<3)) {
			SLOG<<"当前a的值是:"<<*a;
			SLOG<<"当前b的值是:"<<b.load(std::memory_order_relaxed);
		}
	}

}

#include <iostream>
#include <vector>
#include <random>
#include <cstdint>

// 生成随机二进制数据
std::vector<uint8_t> generateRandomData(size_t size) {
	std::vector<uint8_t> buffer(size);
	std::random_device rd;
	std::mt19937 gen(rd());
	std::uniform_int_distribution<uint8_t> dis(0, 255);

	for (size_t i = 0; i < size; ++i) {
		buffer[i] = dis(gen);
	}
	return buffer;
}


TEST(multi_thread_transfer_medium_object,buffer) {
	auto buffer = generateRandomData(1024*1024); // 1MB的随机数据
	// 计时
	auto start = std::chrono::high_resolution_clock::now();

	int iter_num = 0;
	char temp[1024];
	memcpy(temp,buffer.data(),1024*iter_num);
	std::thread t1([start,temp]()
	{
		for (int i=0;i<1024;++i) {
			printf("%02x ", static_cast<unsigned char>(temp[i]));
		}
		auto end = std::chrono::high_resolution_clock::now();
	});
}

#include <iostream>
#include <string>
#include <filesystem>

#define GET_DIR(file) std::filesystem::path(file).parent_path().string()


TEST(A,B) {
	std::cout << GET_DIR(__FILE__)+"/../routes/routes.hh";
}