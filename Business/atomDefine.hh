/************************************************************************
 * 文件名：atomDefine.hh
 * 
 * 描述：
 *   - None 
 * 接口：
 *   - None
 ************************************************************************/
#pragma once

#define REG(route) \
    __attribute__((annotate(route)))

#define REG2(route,arg) \
__attribute__((annotate(route))) \
__attribute__((annotate(#arg)))