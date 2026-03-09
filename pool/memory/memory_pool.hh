/************************************************************************
 * 文件名：memory_pool.h
 * 描述：
 *
 * 接口：
 *   - None
 ************************************************************************/
#pragma once
#include "slab_tier.hh"

namespace mem {

class MemoryPool {
public:
    MemoryPool() {
        for (size_t i = 0; i < kNumTiers; ++i) {
            tiers_[i].init(kTierSizes[i], kTierDefaultCounts[i]);
            tiers_[i].set_tier_index(static_cast<uint8_t>(i));
        }
    }

    ~MemoryPool() = default;
    MemoryPool(const MemoryPool&) = delete;
    MemoryPool& operator=(const MemoryPool&) = delete;

    // 分配 >= size 字节的内存块
    // 返回: {数据指针, 实际容量}
    struct AllocResult {
        void*  ptr;
        size_t capacity;   // 实际可用容量 (>= 请求 size)
        bool   from_pool;  // 是否来自内存池 (false = 直接 malloc)
    };

    AllocResult allocate(size_t size) {
        // 1. 尝试在分级池中分配
        void* ptr{nullptr};
        for (size_t i = 0; i < kNumTiers; ++i) {
            if (size <= kTierSizes[i]) {
                ptr = tiers_[i].allocate();
                if (ptr) {
                    return {ptr, kTierSizes[i], true};
                }
                // 该 tier 耗尽，尝试更大的 tier
            }
        }

        // 3. 直接 malloc
        ptr = std::malloc(size);
        if (!ptr) throw std::bad_alloc();
        return {ptr, size, false};
    }

    void deallocate(void* ptr, const size_t capacity, const bool from_pool) {
        if (!ptr) return;

        if (from_pool) {
            // 归还到对应 tier
            for (size_t i = 0; i < kNumTiers; ++i) {
                if (capacity == kTierSizes[i]) {
                    tiers_[i].deallocate(ptr);
                    return;
                }
            }
            // 不该走到这里
            assert(false && "Unknown pool capacity");
        } else {
            std::free(ptr);
        }
    }

    // 统计信息
    struct Stats {
        struct TierStats {
            size_t block_size;
            size_t total_blocks;
            size_t used_blocks;
        };
        TierStats tiers[kNumTiers];
    };

    Stats stats() const {
        Stats s{};
        for (size_t i = 0; i < kNumTiers; ++i) {
            s.tiers[i].block_size = tiers_[i].block_size();
            s.tiers[i].total_blocks = tiers_[i].block_count();
            s.tiers[i].used_blocks = tiers_[i].alloc_count();
        }
        return s;
    }

private:
    SlabTier tiers_[kNumTiers];
};

}
