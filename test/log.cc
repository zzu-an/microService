//
// Created by an on 2026/3/17.
//

#include "gtest/gtest.h"
#include "log/argtype.hh"
#include "log/byteSerialize.hh"
TEST(LogArgType,FORMAT) {
    int sa = 0;
    std::string b = "feaf";
    double c = 123.2;
    char v[] = "fdef";
    constexpr char c_v[] = "fdef";
    LOG_FORMAT("int/double",sa,0,c,12.3);
    LOG_FORMAT("std::string",b,std::string("Dwafd"));
    LOG_FORMAT("char*","dwa",v,c_v,b.c_str());
}

TEST(LogArgType,size) {
    int sa = 0;
    std::string b = "fe\0af";
    double c = 123.2;
    char v[] = "fdef";
    constexpr char c_v[] = "fdef";
    std::cout << Serialization::serialization_size(sa)<<" ";
    std::cout << Serialization::serialization_size(c)<<" ";
    std::cout << Serialization::serialization_size(b)<<" ";
    std::cout << Serialization::serialization_size(v)<<" ";
    std::cout << Serialization::serialization_size(c_v)<<" ";
    std::cout << Serialization::serialization_size("dwaf\0wafw")<<" ";
    std::cout << Serialization::serialization_size(b.c_str())<<" ";
    std::cout << Serialization::serialization_size(std::string(b))<<" ";

    std::cout<< Serialization::total_size("adfea",sa,b,c,v,c_v);
}


TEST(LogArgType,serialize) {
    char arr[200]{};
    const char* n = "dwafd";
    std::string ddd = "dwafwa";
    char qwqw[] = "dwaf";
    double dou = 1.2;
    auto a = Serialization::total_args(arr,"dad",1,1.1,n,ddd,ddd.c_str(),qwqw,dou);
    int v;
    memcpy(&v,arr,sizeof(v));
    std::cout<<"当前的长度是："<<v<<std::endl;
    for (int i =0;i<v;i++) {
        std::cout << static_cast<short>(arr[i])<<" ";
    }

}


#include "log/log_consumer.hh"
#include "log/log_producer.hh"


TEST(LOGTest,ProduceConsume) {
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

                producer.commit();
            }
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
                producer.commit();
            }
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
}