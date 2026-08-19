/************************************************************************
 * 文件名：
 * 描述：
 *	1 适合 **高频、Object固定大小、可扩容** 的内存池
 *	2 不线程安全
 * 接口：
 *   - None
 ************************************************************************/
#pragma once

#include <atomic>
#include <cstddef>
#include <new>
#include <utility>
#include <cassert>

namespace mem {


class ObjectPool {
private:
	struct FreeNode {
		FreeNode *next;
	};

	struct Chunk {
		Chunk *next;
	};

public:
	explicit ObjectPool(size_t object_size,
	           size_t objects_per_chunk = 1024)
		: object_size_(align(object_size)),
		  objects_per_chunk_(objects_per_chunk) {
		allocate_chunk();
	}

	~ObjectPool() {
		Chunk *c = chunk_list_;
		while (c) {
			Chunk *next = c->next;
			::operator delete(c);
			c = next;
		}
	}

	ObjectPool(const ObjectPool &) = delete;

	ObjectPool &operator=(const ObjectPool &) = delete;

private:
	void *allocate() {
		if (!free_list_)
			allocate_chunk();

		FreeNode *node = free_list_;
		free_list_ = node->next;

		used_.fetch_add(1, std::memory_order_relaxed);
		return node;
	}

	void deallocate(void *ptr) {
		auto *node = static_cast<FreeNode *>(ptr);

		node->next = free_list_;
		free_list_ = node;

		used_.fetch_sub(1, std::memory_order_relaxed);
	}

public:
	template<typename T, typename... Args>
	T * create(Args &&... args) {
		static_assert(!std::is_array_v<T>);

		void *mem = allocate();
		return new(mem) T(std::forward<Args>(args)...);
	}

	template<typename T>
	void destroy(T *obj) {
		if (!obj) return;

		obj->~T();
		deallocate(obj);
	}

public:
	size_t capacity() const {
		return chunks_ * objects_per_chunk_;
	}

	size_t used() const {
		return used_.load(std::memory_order_relaxed);
	}

	size_t free() const {
		return capacity() - used();
	}

private:
	static size_t align(size_t n) {
		const size_t alignment = alignof(std::max_align_t);

		return (n + alignment - 1) & ~(alignment - 1);
	}

	void allocate_chunk() {
		size_t chunk_size =
				sizeof(Chunk) +
				object_size_ * objects_per_chunk_;

		auto *chunk =
				static_cast<Chunk *>(::operator new(chunk_size));

		chunk->next = chunk_list_;
		chunk_list_ = chunk;

		char *start =
				reinterpret_cast<char *>(chunk) + sizeof(Chunk);

		for (size_t i = 0; i < objects_per_chunk_; ++i) {
			auto *node =
					reinterpret_cast<FreeNode *>(start + i * object_size_);

			node->next = free_list_;
			free_list_ = node;
		}

		chunks_++;
	}

private:
	FreeNode *free_list_ = nullptr;
	Chunk *chunk_list_ = nullptr;

	size_t object_size_;
	size_t objects_per_chunk_;

	std::atomic<size_t> used_{0};
	size_t chunks_ = 0;
};
}



#pragma once

#include <array>
#include <atomic>
#include <cassert>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <new>
#include <thread>
#include <type_traits>
#include <utility>
#include <vector>

namespace mem {

class SpinMutex {
public:
    void lock() noexcept {
        std::size_t spins = 0;

        while (flag_.test_and_set(std::memory_order_acquire)) {
            if (++spins >= 64) {
                spins = 0;
                std::this_thread::yield();
            }
        }
    }

    void unlock() noexcept {
        flag_.clear(std::memory_order_release);
    }

private:
    std::atomic_flag flag_ = ATOMIC_FLAG_INIT;
};

class SpinGuard {
public:
    explicit SpinGuard(SpinMutex& mutex) noexcept : mutex_(mutex) {
        mutex_.lock();
    }

    ~SpinGuard() {
        mutex_.unlock();
    }

    SpinGuard(const SpinGuard&) = delete;
    SpinGuard& operator=(const SpinGuard&) = delete;

private:
    SpinMutex& mutex_;
};

/**
 * 固定类型、可扩容、线程安全的分片对象池。
 *
 * T：对象类型
 * ObjectsPerChunk：每次扩容的对象数量
 * ShardCount：分片数量，建议是 2 的幂
 */
template <
    typename T,
    std::size_t ObjectsPerChunk = 1024,
    std::size_t ShardCount = 64
>
class ConcurrentObjectPool {
    static_assert(ObjectsPerChunk > 0);
    static_assert(ShardCount > 0);
    static_assert((ShardCount & (ShardCount - 1)) == 0,
                  "ShardCount 必须是 2 的幂");

private:
    struct Slot {
        Slot* next{nullptr};
        std::uint32_t shard_index{0};

        alignas(T) std::byte storage[sizeof(T)];

        T* object() noexcept {
            return std::launder(reinterpret_cast<T*>(storage));
        }

        static Slot* from_object(T* object) noexcept {
            auto* address = reinterpret_cast<std::byte*>(object);
            return reinterpret_cast<Slot*>(
                address - offsetof(Slot, storage)
            );
        }
    };

    struct Shard {
        SpinMutex mutex;
        Slot* free_list{nullptr};
        std::vector<std::unique_ptr<Slot[]>> chunks;
    };

public:
    ConcurrentObjectPool() = default;

    ~ConcurrentObjectPool() {
        // 对象池析构前，所有业务线程必须停止并归还对象。
        assert(used_.load(std::memory_order_relaxed) == 0);
    }

    ConcurrentObjectPool(const ConcurrentObjectPool&) = delete;
    ConcurrentObjectPool& operator=(const ConcurrentObjectPool&) = delete;
    ConcurrentObjectPool(ConcurrentObjectPool&&) = delete;
    ConcurrentObjectPool& operator=(ConcurrentObjectPool&&) = delete;

    template <typename... Args>
    [[nodiscard]] T* create(Args&&... args) {
        Slot* slot = allocate_slot();

        try {
            T* object = slot->object();
            std::construct_at(
                object,
                std::forward<Args>(args)...
            );

            used_.fetch_add(1, std::memory_order_relaxed);
            return object;
        } catch (...) {
            release_slot(slot);
            throw;
        }
    }

    void destroy(T* object) noexcept {
        if (!object) {
            return;
        }

        Slot* slot = Slot::from_object(object);

        std::destroy_at(object);
        used_.fetch_sub(1, std::memory_order_relaxed);

        release_slot(slot);
    }

    [[nodiscard]] std::size_t used() const noexcept {
        return used_.load(std::memory_order_relaxed);
    }

    [[nodiscard]] std::size_t capacity() const noexcept {
        return capacity_.load(std::memory_order_relaxed);
    }

private:
    static std::size_t current_shard() noexcept {
        // 每个线程只计算一次，避免每次分配都 hash thread::id。
        static thread_local const std::size_t index = [] {
            return std::hash<std::thread::id>{}(
                std::this_thread::get_id()
            ) & (ShardCount - 1);
        }();

        return index;
    }

    Slot* allocate_slot() {
        const std::size_t index = current_shard();
        Shard& shard = shards_[index];

        SpinGuard guard(shard.mutex);

        if (!shard.free_list) {
            allocate_chunk(shard, index);
        }

        Slot* slot = shard.free_list;
        shard.free_list = slot->next;
        slot->next = nullptr;

        return slot;
    }

    void release_slot(Slot* slot) noexcept {
        assert(slot != nullptr);
        assert(slot->shard_index < ShardCount);

        Shard& shard = shards_[slot->shard_index];
        SpinGuard guard(shard.mutex);

        slot->next = shard.free_list;
        shard.free_list = slot;
    }

    void allocate_chunk(Shard& shard, std::size_t shard_index) {
        auto chunk = std::make_unique<Slot[]>(ObjectsPerChunk);

        for (std::size_t i = 0; i < ObjectsPerChunk; ++i) {
            Slot& slot = chunk[i];

            slot.shard_index =
                static_cast<std::uint32_t>(shard_index);

            slot.next = shard.free_list;
            shard.free_list = &slot;
        }

        shard.chunks.push_back(std::move(chunk));

        capacity_.fetch_add(
            ObjectsPerChunk,
            std::memory_order_relaxed
        );
    }

private:
    std::array<Shard, ShardCount> shards_{};

    std::atomic<std::size_t> used_{0};
    std::atomic<std::size_t> capacity_{0};
};

} // namespace mem