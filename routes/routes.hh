/************************************************************************
 * 文件名：routes.hh
 * 
 * 描述：
 *   - None 
 * 接口：
 *   - None
 ************************************************************************/
#pragma once

#include <unordered_map>
#include "Business/atomDefine.hh"
#include "coro/future/Lazy.hh"
#include "service/task.hh"
#include "pool/memory/slice.hh"

using namespace coro;

template<typename Future>

struct FutureTraits;

template<typename T>

struct FutureTraits<Lazy<T>> {

    using value_type = T;

};


class Routes {

public:

    using MemFunc = Lazy<Response>(*)(void*, RequestContext&, mem::Slice&&);

    template<typename T, auto Func>

    static Lazy<Response> invoke(void* obj, RequestContext& ctx, mem::Slice&& slice) {

        using FutureRet = decltype(

            (std::declval<T&>().*Func)(

                std::declval<RequestContext&>(),

                std::declval<mem::Slice&&>()

            )

        );

        using Ret = typename FutureTraits<std::decay_t<FutureRet>>::value_type;
        // Lazy<response> 返回的这个结构体 但是没有执行
        auto value = co_await (static_cast<T*>(obj)->*Func)(ctx, std::move(slice));
        // Ret value;

        co_return Response{

            std::make_unique<Result<Ret>>(std::move(value))

        };

    }

    inline static std::unordered_map<std::string, MemFunc> actions_{};

    std::unordered_map<std::string, void*> servicers_;

    template<typename Service, auto Func>

    static void registerAction(const std::string& route) {
        actions_[route] = &Routes::invoke<Service, Func>;

    }

};

/*
 * switch + hash
 */

#define REG_ACTION(route, cls, func)                  \
    static bool _reg_##cls##_##func = [](){           \
        Routes::registerAction<cls, &cls::func>(route); \
        return true;                                  \
    }()

