/************************************************************************
 * 文件名：memory_pool.h
 * 描述：
 *
 * 接口：
 *   - None
 ************************************************************************/
#pragma once

// ============================================================================
// Tiered Memory Pool — 分级内存池
// 用途: 跨线程数据传输，SPSC 模型，变长数据切片传输
//
// 分级策略:
//   Tier 0: ≤256B     Tier 1: ≤1KB     Tier 2: ≤4KB
//   Tier 3: ≤16KB     Tier 4: ≤64KB    Tier 5: ≤256KB
//   Tier 6: >256KB    直接分配 (可选 LRU 缓存)
// ============================================================================

#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <atomic>
#include <cassert>
#include <array>
#include <mutex>
#include <algorithm>
#include <new>
#include <vector>

namespace mempool {

// ---------------------------------------------------------------------------
// 配置常量
// ---------------------------------------------------------------------------
inline constexpr size_t kTierSizes[] = {
    256,        // Tier 0
    1024,       // Tier 1: 1KB
    4096,       // Tier 2: 4KB
    16384,      // Tier 3: 16KB
    65536,      // Tier 4: 64KB
    262144,     // Tier 5: 256KB
};
inline constexpr size_t kNumTiers = sizeof(kTierSizes) / sizeof(kTierSizes[0]);

// 每个 Tier 默认预分配块数 (可根据实际场景调节)
inline constexpr size_t kTierDefaultCounts[] = {
    256,    // Tier 0: 256 × 256B   = 64KB
    128,    // Tier 1: 128 × 1KB    = 128KB
    64,     // Tier 2: 64  × 4KB    = 256KB
    32,     // Tier 3: 32  × 16KB   = 512KB
    16,     // Tier 4: 16  × 64KB   = 1MB
    8,      // Tier 5: 8   × 256KB  = 2MB
};

// 大块 LRU 缓存大小 (MB级别用)
inline constexpr size_t kLargeCacheCapacity = 4;

// 缓存行大小，用于对齐
inline constexpr size_t kCacheLineSize = 64;

// ---------------------------------------------------------------------------
// FreeList — 无锁单线程 freelist (同一 tier 内部使用)
// 注意: 分配和释放可能来自不同线程 (SPSC)，因此用 atomic
// ---------------------------------------------------------------------------
struct FreeNode {
    FreeNode* next;
};

class alignas(kCacheLineSize) SlabTier {
public:
    SlabTier() = default;
    ~SlabTier() { destroy(); }

    // 禁止拷贝/移动
    SlabTier(const SlabTier&) = delete;
    SlabTier& operator=(const SlabTier&) = delete;

    void init(size_t block_size, size_t block_count) {
        block_size_ = block_size;
        block_count_ = block_count;
        // 每个块前面加个 header 记录所属 tier 信息
        actual_block_size_ = block_size + sizeof(BlockHeader);

        // 分配整块内存，对齐到缓存行
        pool_mem_ = static_cast<uint8_t*>(
            std::aligned_alloc(kCacheLineSize, actual_block_size_ * block_count));
        if (!pool_mem_) {
            throw std::bad_alloc();
        }

        // 构建 freelist
        for (size_t i = 0; i < block_count; ++i) {
            uint8_t* ptr = pool_mem_ + i * actual_block_size_;
            auto* header = reinterpret_cast<BlockHeader*>(ptr);
            header->tier_index = 0xFF; // 稍后设置
            header->block_size = static_cast<uint32_t>(block_size);

            auto* node = reinterpret_cast<FreeNode*>(ptr + sizeof(BlockHeader));
            node->next = free_head_.load(std::memory_order_relaxed);
            free_head_.store(node, std::memory_order_relaxed);
        }

        alloc_count_.store(0, std::memory_order_relaxed);
    }

    void set_tier_index(uint8_t idx) {
        // 回填 tier 索引到所有 block header
        for (size_t i = 0; i < block_count_; ++i) {
            uint8_t* ptr = pool_mem_ + i * actual_block_size_;
            auto* header = reinterpret_cast<BlockHeader*>(ptr);
            header->tier_index = idx;
        }
    }

    // 分配一个块，返回数据区域指针 (跳过 header)
    void* allocate() {
        // 使用锁保护 freelist 操作 (SPSC 下竞争极少，几乎不会自旋)
        std::lock_guard<SpinLock> lock(lock_);
        FreeNode* node = free_head_.load(std::memory_order_relaxed);
        if (!node) return nullptr;
        free_head_.store(node->next, std::memory_order_relaxed);
        alloc_count_.fetch_add(1, std::memory_order_relaxed);
        return static_cast<void*>(node);
    }

    // 归还一个块
    void deallocate(void* ptr) {
        auto* node = static_cast<FreeNode*>(ptr);
        std::lock_guard<SpinLock> lock(lock_);
        node->next = free_head_.load(std::memory_order_relaxed);
        free_head_.store(node, std::memory_order_relaxed);
        alloc_count_.fetch_sub(1, std::memory_order_relaxed);
    }

    size_t block_size() const { return block_size_; }
    size_t block_count() const { return block_count_; }
    size_t alloc_count() const { return alloc_count_.load(std::memory_order_relaxed); }

private:
    // Block Header: 每个块前面的元数据
    struct BlockHeader {
        uint8_t  tier_index;
        uint8_t  reserved[3];
        uint32_t block_size;
    };
    static_assert(sizeof(BlockHeader) == 8);

    // 简单自旋锁 (SPSC 场景下竞争极低)
    struct SpinLock {
        std::atomic_flag flag_ = ATOMIC_FLAG_INIT;
        void lock() {
            while (flag_.test_and_set(std::memory_order_acquire)) {
                // 自旋等待
            }
        }
        void unlock() {
            flag_.clear(std::memory_order_release);
        }
    };

    void destroy() {
        if (pool_mem_) {
            std::free(pool_mem_);
            pool_mem_ = nullptr;
        }
    }

    uint8_t*            pool_mem_ = nullptr;
    size_t              block_size_ = 0;
    size_t              block_count_ = 0;
    size_t              actual_block_size_ = 0;
    std::atomic<size_t> alloc_count_{0};
    std::atomic<FreeNode*> free_head_{nullptr};
    SpinLock            lock_;
};

// ---------------------------------------------------------------------------
// LargeBlockCache — MB 级别大块的 LRU 缓存
// 避免频繁 malloc/free，但不像小块那样常驻
// ---------------------------------------------------------------------------
class LargeBlockCache {
public:
    explicit LargeBlockCache(size_t capacity = kLargeCacheCapacity)
        : capacity_(capacity) {}

    ~LargeBlockCache() {
        for (auto& entry : entries_) {
            if (entry.ptr) std::free(entry.ptr);
        }
    }

    LargeBlockCache(const LargeBlockCache&) = delete;
    LargeBlockCache& operator=(const LargeBlockCache&) = delete;

    // 尝试从缓存获取 >= size 的块
    void* acquire(size_t size) {
        std::lock_guard<std::mutex> lock(mtx_);
        // 找最小的 >= size 的缓存块
        int best = -1;
        for (int i = 0; i < static_cast<int>(entries_.size()); ++i) {
            if (entries_[i].ptr && entries_[i].capacity >= size) {
                if (best < 0 || entries_[i].capacity < entries_[best].capacity) {
                    best = i;
                }
            }
        }
        if (best >= 0) {
            void* ptr = entries_[best].ptr;
            entries_[best].ptr = nullptr;
            entries_[best].capacity = 0;
            return ptr;
        }
        return nullptr;
    }

    // 归还大块到缓存, 如果缓存满了则淘汰最小的
    void release(void* ptr, size_t capacity) {
        std::lock_guard<std::mutex> lock(mtx_);
        // 找空位
        for (auto& entry : entries_) {
            if (!entry.ptr) {
                entry.ptr = ptr;
                entry.capacity = capacity;
                return;
            }
        }
        // 缓存满了，淘汰最小的（如果当前块更大则替换）
        size_t min_idx = 0;
        for (size_t i = 1; i < entries_.size(); ++i) {
            if (entries_[i].capacity < entries_[min_idx].capacity) {
                min_idx = i;
            }
        }
        if (capacity > entries_[min_idx].capacity) {
            std::free(entries_[min_idx].ptr);
            entries_[min_idx].ptr = ptr;
            entries_[min_idx].capacity = capacity;
        } else {
            std::free(ptr);
        }
    }

private:
    struct CacheEntry {
        void*  ptr = nullptr;
        size_t capacity = 0;
    };

    size_t capacity_;
    std::vector<CacheEntry> entries_{capacity_};
    std::mutex mtx_;
};

// ---------------------------------------------------------------------------
// MemoryPool — 统一入口
// ---------------------------------------------------------------------------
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
        for (size_t i = 0; i < kNumTiers; ++i) {
            if (size <= kTierSizes[i]) {
                void* ptr = tiers_[i].allocate();
                if (ptr) {
                    return {ptr, kTierSizes[i], true};
                }
                // 该 tier 耗尽，尝试更大的 tier
            }
        }

        // 2. 超过 256KB 或池耗尽 → 大块处理
        // 先尝试 LRU 缓存
        void* ptr = large_cache_.acquire(size);
        if (ptr) {
            return {ptr, size, false};  // 注: 缓存块实际可能更大
        }

        // 3. 直接 malloc
        ptr = std::malloc(size);
        if (!ptr) throw std::bad_alloc();
        return {ptr, size, false};
    }

    void deallocate(void* ptr, size_t capacity, bool from_pool) {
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
            std::free(ptr);
        } else {
            // 大块: 尝试放入 LRU 缓存
            if (capacity > kTierSizes[kNumTiers - 1]) {
                large_cache_.release(ptr, capacity);
            } else {
                std::free(ptr);
            }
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
    LargeBlockCache large_cache_;
};

} // namespace mempool
