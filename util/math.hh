#pragma once

#include <cstdint>


namespace user{

    inline uint32_t align_up_pow2_builtin(uint32_t n) {
        if (n <= 1) return 1;
        int leading_zeros = __builtin_clz(n - 1);
        return 1U << (32 - leading_zeros);
    }

};