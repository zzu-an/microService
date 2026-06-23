/************************************************************************
 * 文件名：atomDefine.hh
 * 
 * 描述：
 *   - None 
 * 接口：
 *   - None
 ************************************************************************/
#pragma once

// #define REG(route) \
//     __attribute__((annotate(route)))

#define REG(route) [[clang::annotate(route)]]

//
// #define REG2(route,arg) \
// __attribute__((annotate(route))) \
// __attribute__((annotate(#arg)))
#include <atomic>
#include <cstdint>
#include <memory>


struct TypeRegistry {
    static uint32_t nextId() {
        static std::atomic<uint32_t> id = 0;
        return id++;
    }
};

template<typename T>
struct TypeInfo {
    static uint32_t id() {
        static uint32_t _id = TypeRegistry::nextId();
        return _id;
    }
};



// 所有响应类的基类
struct IResult {
    IResult()= default;
    virtual ~IResult() = default;
    virtual uint32_t typeId() const = 0;
};



// 业务返回值不要返回裸指针。
template<typename T>
struct Result:IResult {

    T value;

    explicit Result(T t):value(std::move(t)){}

    ~Result() = default;

    uint32_t typeId() const override {
        return TypeInfo<T>::id();
    };

};


struct Response {
    std::unique_ptr<IResult> value;
};



