#include "routes/routes.hh"
#include <cxxabi.h>

#include "Business/atomTest.hh"


int main() {



	for (auto& kv : route_inst.actions_) {
		int status;
		char* demangled = abi::__cxa_demangle(typeid(kv.second).name(), 0, 0, &status);
		std::cout << kv.first << " : " << (status == 0 ? demangled : typeid(kv.second).name()) << std::endl;
		std::free(demangled);
	}

	atomTest test{};
	TaskContext context;
	auto future = (route_inst.actions_["/test_user"])(&test,context,mem::Slice());
	future.resume();
	// while (true) {
	scheduler_t::instance().run();
	// }


	return 0;
}
