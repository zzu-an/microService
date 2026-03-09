/************************************************************************
 * 文件名：pool.h
 * 描述：分级内存池
 * 注意：不要跨线程free
 * 接口：
 *   - None
 ************************************************************************/
#pragma once
#include <atomic>
#include <cassert>
#include <cstdlib>

namespace mem {
/// 每层元素大小
inline constexpr size_t kTierSizes[] = {
	256,        // Tier 0
	1024,       // Tier 1: 1KB
	4096,       // Tier 2: 4KB
	16384,      // Tier 3: 16KB
	65536,      // Tier 4: 64KB
	262144,     // Tier 5: 256KB
};
/// 层数
inline constexpr size_t kNumTiers = sizeof(kTierSizes) / sizeof(kTierSizes[0]);
/// 每个 Tier 默认预分配块数
inline constexpr size_t kTierDefaultCounts[] = {
	256,    // Tier 0: 256 × 256B   = 64KB
	128,    // Tier 1: 128 × 1KB    = 128KB
	64,     // Tier 2: 64  × 4KB    = 256KB
	32,     // Tier 3: 32  × 16KB   = 512KB
	16,     // Tier 4: 16  × 64KB   = 1MB
	8,      // Tier 5: 8   × 256KB  = 2MB
};
/// 缓存行大小，用于对齐
inline constexpr size_t kCacheLineSize = 64;

/*
 * 1 线程安全(SPMC)
 * 2 必须保证每个slab单所有者（这里通过slice限制）
 */
class SlabTier {
	struct FreeNode {
		FreeNode* next;
	};
    // Block Header: 每个块前面的元数据
    struct BlockHeader {
        uint8_t  tier_index;// 当前第几层
        uint8_t  reserved[3]; // 预留位 + 填充位
        uint32_t block_size; // 块大小
    };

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
        FreeNode* node = free_head_.load(std::memory_order_acquire);

        while (node) {
            FreeNode* next = node->next;
            // 尝试原子把 head 移到 next
            if (free_head_.compare_exchange_weak(node, next,
                                                 std::memory_order_acquire,
                                                 std::memory_order_relaxed)) {
                alloc_count_.fetch_add(1, std::memory_order_relaxed);
                return static_cast<void*>(node);
                                                 }
            // compare_exchange_weak 会更新 node 为最新 head
        }

        // freelist 空
        return nullptr;
    }

    // 归还一个块
    void deallocate(void* ptr) {
        auto* node = static_cast<FreeNode*>(ptr);

        FreeNode* head = free_head_.load(std::memory_order_relaxed);
        do {
            node->next = head;
        } while (!free_head_.compare_exchange_weak(head, node,
                                                   std::memory_order_release,
                                                   std::memory_order_relaxed));

        alloc_count_.fetch_sub(1, std::memory_order_relaxed);
    }

    size_t block_size() const { return block_size_; }
    size_t block_count() const { return block_count_; }
    size_t alloc_count() const { return alloc_count_.load(std::memory_order_relaxed); }

private:

    static_assert(sizeof(BlockHeader) == 8);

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
};



} // namespace mempool








