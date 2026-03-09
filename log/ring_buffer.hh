/************************************************************************
 * 文件名：log_buffer.h
 * 描述：
 *
 * 接口：
 *   - None
 ************************************************************************/
#pragma once
#include <algorithm>
#include <assert.h>
#include <atomic>
#include <cstdint>
#include "format.hh"

#define PAGE_SIZE (1024*64u) // 64KB
#define BUFFER_SIZE (1024*1024*4u) // 4MB
#define MAX_LOG_SIZE (2 * 1024u) // 2KB



struct PageInfo {
public:
	int current_pos_;
	uint32_t page_size_;
	char* data_;
public:
	explicit PageInfo(char* data):page_size_(PAGE_SIZE),data_(data),current_pos_(0){}

	PageInfo(const PageInfo &other)
		: current_pos_(other.current_pos_),
		  page_size_(other.page_size_),
		  data_(other.data_) {
	}

	PageInfo(PageInfo &&other) noexcept = default;

	PageInfo & operator=(const PageInfo &other) {
		if (this == &other)
			return *this;
		current_pos_ = other.current_pos_;
		page_size_ = other.page_size_;
		data_ = other.data_;
		return *this;
	}

	PageInfo & operator=(PageInfo &&other) noexcept = default;

	char* data() const {
		return data_ + current_pos_;
	}

	uint32_t free_size() const {
		return page_size_ - current_pos_;
	}

	void append(uint32_t pos) {
		current_pos_ += pos;
	}
};


/*
 * FIXME:目前对于处理buffer被装满的情况，直接丢弃 没有扩容
 */
class RingBuffer{
public:
	explicit RingBuffer(char* mem_ptr)
		: current_page_({}) {
		base_ = mem_ptr;
		head_ = 0;
		tail_ = 0;
		char *first_block = NextBlock(); // 现在 head_=0，安全
		current_page_ = PageInfo(first_block);
	}

	char* NextBlock() {
		if (IsFull()) {
			return nullptr;
		}
		auto* res = base_ + head_;
		head_ = (head_ + PAGE_SIZE)%BUFFER_SIZE;
		return res;
	}

	void FreeBlock() {
		int count = read_byte.exchange(0,std::memory_order_relaxed);
		tail_+=count;
	}

	bool IsFull() const {
		if ((head_+PAGE_SIZE)%BUFFER_SIZE == tail_)return true;
		return false;
	}

	bool IsEmpty() const {
		if (tail_ == head_)return true;
		return false;
	}

	PageInfo& GetCurrentPage() {
		return current_page_;
	}

	char* GetBasePtr() const {
		return base_;
	}

	~RingBuffer() {
		if (!base_) {
			delete base_;
		}
	}
private:
	PageInfo current_page_;
	// 块运算
	uint32_t head_;
	uint32_t tail_;
	char* base_;
	std::atomic<uint32_t> read_byte;
};

