//
// Created by an on 2026/3/14.
//

#include "routes/routes.hh"
#include "Business/atomTest.hh"

// REG_ACTION(R"(/test_user)",atomTest,test_user);
static bool _reg_atomTest_test_user = []() {
    route_inst.registerAction(R"(/test_user)", Routes::invoke<atomTest, &atomTest::test_user>);
    return true;
}();

#include <cxxabi.h>
#include <gtest/gtest.h>
TEST(A1,B){

    for (auto kv:route_inst.actions_) {
        std::cout<<kv.first <<":" << typeid(kv.second).name()<<std::endl;
    }
    std::cout<<"==========="<<std::endl;
    for (auto& kv : route_inst.actions_) {
        int status;
        char* demangled = abi::__cxa_demangle(typeid(kv.second).name(), 0, 0, &status);
        std::cout << kv.first << " : " << (status == 0 ? demangled : typeid(kv.second).name()) << std::endl;
        std::free(demangled);
    }




    // atomTest test{};
    // TaskContext context;
    // auto future = (route_inst.actions_["/test_user"])(&test,context,mem::Slice());
    // future.resume();
    // while (true) {
    // 	scheduler_t::instance().run();
    // }
    std::cout<<"执行结束";
}