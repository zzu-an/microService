//
// Created by an on 2026/3/14.
//

#include "routes/routes.hh"
#include "Business/atomTest.hh"

REG_ACTION(R"(/test_user111)",atomTest,test_user);

#include <cxxabi.h>
#include <gtest/gtest.h>


TEST(A1,B){

    for (const auto& kv:Routes::actions_) {
        std::cout<<kv.first <<":" << typeid(kv.second).name()<<std::endl;
    }
    std::cout<<"==========="<<std::endl;
    for (auto& kv : Routes::actions_) {
        int status;
        char* demangled = abi::__cxa_demangle(typeid(kv.second).name(), 0, 0, &status);
        std::cout << kv.first << " : " << (status == 0 ? demangled : typeid(kv.second).name()) << std::endl;
        std::free(demangled);
    }

    std::cout<<"执行结束";
}