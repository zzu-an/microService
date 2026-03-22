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
    future_t test_user(TaskContext& task_context,mem::Slice&& slice) {
        std::cout<<"当前的函数是："<<"test_user"<< std::endl;
        co_return;
    };

    REG("/check_id")
    future_t check_id(TaskContext& task_context,mem::Slice&& slice){};


    REG("/test_name")
    future_t test_name(TaskContext& task_context,mem::Slice&& slice){};



    void init() {
        printf("当前test类的初始化...");
    };

private:
    const char* __prefix = "/test";
};


class atomRRR:public atomTest {
public:
    REG("/errr")
    future_t test_user(TaskContext& task_context,mem::Slice&& slice){};

    REG("/r")
    future_t check_id(TaskContext& task_context,mem::Slice&& slice){};


    REG("/rr")
    future_t test_name(TaskContext& task_context,mem::Slice&& slice){};



    void init() override {
        printf("当前test类的初始化...");
    };

private:
    const char e[12] = "dwaf";
    const char* __prefix = "/ter";
};

