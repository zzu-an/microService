/************************************************************************
 * 文件名：atomTest.hh
 * 
 * 描述：
 *   - None 
 * 接口：
 *   - None
 ************************************************************************/
#pragma once
#include "atomBase.hh"



class atomTest:public AtomBase<atomTest> {
public:
    REG("/test_user")
    future_t<void> test_user(TaskContext& task_context,mem::Slice&& slice) {
        std::cout<<"当前的函数是："<<"test_user"<< std::endl;
        co_return;
    };

    void init() {
        printf("当前atomTest类的初始化...");
    };

private:
    const char* __prefix = "/test";
};


class atomRRR:public atomTest {
public:


    REG("/r")
    future_t<int> check_id(TaskContext& task_context,mem::Slice&& slice) {
        co_return 12;
    };

    void init() override {
        printf("当前atomRRR类的初始化...");
    };

private:
    const char* __prefix = "/ter";
};

