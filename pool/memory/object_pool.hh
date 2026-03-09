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
