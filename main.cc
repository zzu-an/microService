
#include "log/log_consumer.hh"
#include "log/log_producer.hh"
#include "thread"
#include "log/byteSerialize.hh"


std::ostream* LoggerSingle::out = &std::cout;
int main() {
	GlogalQueue<> global = GlogalQueue<>::instance();
	LoggerConsumer consumer;

	std::thread a([]() {
		while (true) {
			const char* n = "dwafd";
			std::string ddd = "dwafwa";
			char qwqw[] = "dwaf";
			double dou = 1.2;
			int len = Serialization::total_size("a2",2,1.1,n,ddd,ddd.c_str(),qwqw);
			auto p = producer.push(len);
			if (!p) {
				LOG<<"满了";
			}else {
				auto a = Serialization::total_args(p,"a2",2,1.1,n,ddd,ddd.c_str(),qwqw);


			}
			producer.commit();
			sleep(1);
		}
	});
	std::thread a1([]() {
		while (true) {
			const char* n = "dwafd";
			std::string ddd = "dwafwa";
			char qwqw[] = "dwaf";
			double dou = 1.2;
			int len = Serialization::total_size("a1",1,1.1,n,ddd,ddd.c_str(),qwqw,dou);
			auto p = producer.push(len);
			if (!p) {
				LOG<<"满了";
			}else {
				auto a = Serialization::total_args(p,"a1",1,1.1,n,ddd,ddd.c_str(),qwqw,dou);

			}
			producer.commit();
			sleep(1);
		}
	});


	while (true) {
		int count = 0;
		for (auto q:GlogalQueue<M>::log_queue) {
			consumer.pop(q);
			count++;
		}
		std::cout<<"当前的队列长度为:" << count<<std::endl;
		sleep(2);
	}

	return 0;
}

