#include "log/log_interface.hh"
#include "log/byteSerialize.hh"
#include "log/log_consumer.hh"
#include "log/log_producer.hh"

int main() {
	GlogalQueue<> global = GlogalQueue<>::instance();
	LoggerConsumer consumer;
	start_time_updater();
	std::atomic<uint64_t> g_id{0};



	std::thread t1([&]() {
		sleep(1);
		std::string aa = "Dwf";
		LOG_WARN("测试1{} {} {}",1,"Fawf",aa);
		while (true) {}
	});

	std::thread t2([&]() {
		sleep(1);
		std::string aa = "Dwf";
		LOG_WARN("测试2{} {} {}",1,"Fawf",aa);
		while (true) {}
	});

	sleep(2);
	GlogalQueue<M>::instance().sync_queue();
	LOG_WARN("主线程");

	while (true) {

		for (auto q:global.log_queue) {

			LoggerConsumer::pop(q,LoggerConsumer::consume_log);
		}

		// LOG<< "当前数目是："<< count;
	}
}


