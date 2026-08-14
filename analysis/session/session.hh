/************************************************************************
 * 文件名：session.hh
 * 
 * 描述：
 *   - None 
 * 接口：
 *   - None
 ************************************************************************/
#pragma once
#include "coro/future/Lazy.hh"
struct Connection;

struct Session {
public:
    virtual ~Session() = default;

    virtual Lazy<void> run(Connection& conn) = 0;
};
