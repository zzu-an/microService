/************************************************************************
 * 文件名：common.hh
 * 
 * 描述：
 *   - None 
 * 接口：
 *   - None
 ************************************************************************/
#pragma once
#include <stdexcept>

#include "util/commonMicro.hh"

inline void logicAssert(const bool x,const char* errorMsg) {
    if (x) AS_LIKELY return;
    throw std::logic_error(errorMsg);
}
