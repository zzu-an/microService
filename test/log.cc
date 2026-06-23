//
// Created by an on 2026/3/17.
//

#include "gtest/gtest.h"

// TEST(LogArgType,FORMAT) {
//     int sa = 0;
//     std::string b = "feaf";
//     double c = 123.2;
//     char v[] = "fdef";
//     constexpr char c_v[] = "fdef";
//     LOG_FORMAT("int/double",sa,0,c,12.3);
//     LOG_FORMAT("std::string",b,std::string("Dwafd"));
//     LOG_FORMAT("char*","dwa",v,c_v,b.c_str());
// }
//
// TEST(LogArgType,size) {
//     int sa = 0;
//     std::string b = "fe\0af";
//     double c = 123.2;
//     char v[] = "fdef";
//     constexpr char c_v[] = "fdef";
//     std::cout << Serialization::serialization_size(sa)<<" ";
//     std::cout << Serialization::serialization_size(c)<<" ";
//     std::cout << Serialization::serialization_size(b)<<" ";
//     std::cout << Serialization::serialization_size(v)<<" ";
//     std::cout << Serialization::serialization_size(c_v)<<" ";
//     std::cout << Serialization::serialization_size("dwaf\0wafw")<<" ";
//     std::cout << Serialization::serialization_size(b.c_str())<<" ";
//     std::cout << Serialization::serialization_size(std::string(b))<<" ";
//
//     std::cout<< Serialization::total_size("adfea",sa,b,c,v,c_v);
// }
//
//
// TEST(LogArgType,serialize) {
//     char arr[200]{};
//     const char* n = "dwafd";
//     std::string ddd = "dwafwa";
//     char qwqw[] = "dwaf";
//     double dou = 1.2;
//     auto a = Serialization::total_args(arr,"dad",1,1.1,n,ddd,ddd.c_str(),qwqw,dou);
//     int v;
//     memcpy(&v,arr,sizeof(v));
//     std::cout<<"当前的长度是："<<v<<std::endl;
//     for (int i =0;i<v;i++) {
//         std::cout << static_cast<short>(arr[i])<<" ";
//     }
//
// }
//
//
#include "log/log_consumer.hh"
#include "log/log_producer.hh"


// TEST(LOGTest,ProduceConsume) {
//     GlogalQueue<> global = GlogalQueue<>::instance();
//     LoggerConsumer consumer;
//
//     std::thread a([]() {
//         while (true) {
//             const char* n = "dwafd";
//             std::string ddd = "dwafwa";
//             char qwqw[] = "dwaf";
//             double dou = 1.2;
//             bool len = func111("a2",2,1.1,n,ddd,ddd.c_str(),qwqw);
//             sleep(1);
//         }
//     });
//     std::thread a1([]() {
//         while (true) {
//             const char* n = "dwafd";
//             std::string ddd = "dwafwa";
//             char qwqw[] = "dwaf";
//             double dou = 1.2;
//             int len = Serialization::total_size("a1",1,1.1,n,ddd,ddd.c_str(),qwqw,dou);
//             auto p = producer.push(len);
//             if (!p) {
//                 LOG<<"满了";
//             }else {
//                 auto a = Serialization::total_args(p,"a1",1,1.1,n,ddd,ddd.c_str(),qwqw,dou);
//                 producer.commit();
//             }
//             sleep(1);
//         }
//     });
//
//
//     while (true) {
//         int count = 0;
//         for (auto q:GlogalQueue<M>::log_queue) {
//             consumer.pop(q);
//             count++;
//         }
//         std::cout<<"当前的队列长度为:" << count<<std::endl;
//         sleep(2);
//     }
// }


#include <unordered_map>

struct UnionKey {
    std::string first{};
    std::vector<ArgType> second{};

    UnionKey() : first(), second() {}

    UnionKey(const std::string &first, const std::vector<ArgType> &second)
        : first(first),
          second(second) {
    }
    // 判断主键是否相同
    bool operator==(const UnionKey &other) const {

        if (other.second.size() != second.size() || first != other.first) {
            return false;
        }
        for (int i=second.size()-1;i>=0;i--) {
            if (other.second[i]!=second[i]) {
                return false;
            }
        }
        return true;
    }

    static size_t hash_vec(const std::vector<ArgType>& vec) {
        size_t hash = 0;
        for (ArgType v:vec) {
            hash ^= static_cast<size_t>(v);
            hash *= 0x9e370001;
        }
        return hash;
    }
    // hash函数
    size_t operator()(const UnionKey& key) const {
        auto key1 = std::hash<std::string>{}(first);
        auto key2 = hash_vec(second);

        return key1 ^(key2 << 1);
    }

    [[nodiscard]] std::string to_string() const {
        std::string res = "{";
        for (const auto v:second) {
            res += std::string(argTypeToString(v)) + ",";
        }
        res +="}";
        return "UnionKey{" + first +","+res +"}";
    }
};


std::unordered_map<UnionKey,int,UnionKey> q{};
int count = 1;
#define LOG_QQ(fmt, ...) key_pair(fmt,##__VA_ARGS__)

template<typename ... Args>
size_t key_pair(const char* fmt,Args... args) {
    UnionKey t;
    t.first = fmt;
    if constexpr (sizeof...(args) > 0) {
        t.second = {make_arg(args).type...};
    }

    if (!q.contains(t)) {
        q[t] = count++;
    }
    return q[t];
}

#include "log/log_interface.hh"
TEST(Log_define,log_debug) {
    GlogalQueue<> global = GlogalQueue<>::instance();
    LoggerConsumer consumer;
    start_time_updater();
    std::atomic<uint64_t> g_id{0};
    sleep(1);
    std::thread t1([&]() {
        sleep(1);
        while (true) {
            // LOG_WARN("dwaffwa");
            // LOG_WARN("dwaffwa{}",1);
            // LOG_WARN("dwaffwa{}{}",2,"dwa");
            // LOG_WARN("dwaffwa{}",1.1); // 到这里 正好2^8 ... 巧合 太巧合了
            //
            // LOG_WARN("dwaf32",1.2);
            uint64_t a =  g_id.fetch_add(1, std::memory_order_relaxed);
            LOG_WARN("id={}", a);

        }
    });

    std::thread t2([&]() {
        sleep(1);
        while (true) {
            // LOG_WARN("dwaffwa");
            // LOG_WARN("dwaffwa",1);
            // LOG_WARN("dwaffwa",1,"dwaf");
            // LOG_WARN("dwaffwa",1.1); // 到这里 正好2^8 ... 巧合 太巧合了
            // LOG_WARN("dwaf32",1.2);
            uint64_t a =  g_id.fetch_add(1, std::memory_order_relaxed);
            LOG_WARN("id={}", a);
        }
    });

    while (true) {

        for (auto q:global.log_queue) {

            LoggerConsumer::pop(q,LoggerConsumer::consume_log);
        }

        // LOG<< "当前数目是："<< count;
    }
}


TEST(aa,order) {
    GlogalQueue<> global = GlogalQueue<>::instance();
    LoggerConsumer consumer;
    start_time_updater();
    std::atomic<uint64_t> g_id{0};



    std::thread t1([&]() {
        sleep(1);
        int vvv = 0;
        while (true) {
            // uint64_t a =  g_id.fetch_add(1, std::memory_order_relaxed);
            vvv++;
            LOG_WARN("id={}", vvv);

        }
    });

    std::thread t2([&]() {
        sleep(1);
        int vvv = 0;
        while (true) {
            // uint64_t a =  g_id.fetch_add(1, std::memory_order_relaxed);
            vvv++;
            LOG_WARN("id={}", vvv);
        }
    });

    sleep(2);
    GlogalQueue<M>::instance().sync_queue();
    while (true) {

        for (auto q:global.log_queue) {
            LOG_INFO("进入线程 ：{}", q->thread_id);
            LoggerConsumer::pop(q,LoggerConsumer::consume_log);
        }

        // LOG<< "当前数目是："<< count;
    }
}





TEST(LOGFMT,KeyPair) {

    std::cout<< LOG_QQ("dawdwf","dawd",1,1.1)<<"\n";

    std::cout<<LOG_QQ("dw21111",1,1.1)<<"\n";

    std::cout<<LOG_QQ("dw21111",1,2.1)<<"\n";

    std::cout<<LOG_QQ("dw21111")<<"\n";

    std::cout<<LOG_QQ("dw21111",1)<<"\n";


    for (auto kv:q) {
        std::cout<<kv.first.to_string() <<" " << kv.second<<std::endl;
    }
}




TEST(LOGFMT,HASH) {



    std::vector<ArgType> v = {ArgType::INT};
    std::vector<ArgType> v1 = {ArgType::STRING_VIEW};
    std::vector<ArgType> v2 = {ArgType::DOUBLE};
    std::vector<ArgType> v3 = {ArgType::INT,ArgType::STRING_VIEW,ArgType::DOUBLE};
    std::vector<ArgType> v4 = {ArgType::STRING_VIEW,ArgType::INT,ArgType::DOUBLE};
    std::vector<ArgType> v5 = {ArgType::STRING_VIEW,ArgType::DOUBLE,ArgType::INT};
    std::vector<ArgType> v6 = {ArgType::DOUBLE,ArgType::STRING_VIEW,ArgType::INT};

    for (auto t:{v,v1,v2,v3,v4,v5,v6}) {
        std::cout<<UnionKey::hash_vec(t)<<std::endl;
    }


}