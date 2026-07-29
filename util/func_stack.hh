/************************************************************************
 * 文件名：func_stack.hh
 * 
 * 描述：
 *   - None 
 * 接口：
 *   - None
 ************************************************************************/
#pragma once

#include <cstdlib>
#include <execinfo.h>
#include <iostream>

inline void print_backtrace() {
    void* array[20];
    int size = backtrace(array, 20);
    char** strings = backtrace_symbols(array, size);

    for (int i = 0; i < size; ++i)
        std::cerr << strings[i] << '\n';

    free(strings);
}

