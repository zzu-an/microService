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

#include "../coro/future/future.hh"
#include "../service/task.hh"
#include "../pool/memory/slice.hh"

using namespace coro;

class Routes {
public:
    using MemFunc = future_t<void>(*)(void*,TaskContext&,mem::Slice&&);

    template<typename T,future_t<void> (T::*Func)(TaskContext& ctx,mem::Slice&& slice)>
    static future_t<void> invoke(void* obj,TaskContext& ctx,mem::Slice&& slice) {
        return (static_cast<T*>(obj)->*Func)(ctx,std::move(slice));
    }

    inline static std::unordered_map<std::string,MemFunc> actions_{};
    std::unordered_map<std::string,void*> servicers_;



    static void registerAction(std::string route,MemFunc action) {
        actions_[route] = action;
    }

};

/*
 * switch + hash
 */


static Routes route_inst;

#define REG_ACTION(route,cls,func)                     \
    static bool _reg_##cls##_##func = [](){            \
        route_inst.registerAction(                     \
            route,                                     \
            Routes::invoke<cls,&cls::func>             \
        );                                             \
        return true;                                   \
    }()

