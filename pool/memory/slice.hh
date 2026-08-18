/************************************************************************
 * 文件名：slice.h
 * 描述：
 *
 * 接口：
 *   - None
 ************************************************************************/
#pragma once

#include <cstring>

#include "./memory_pool.hh"

namespace mem {
class Slice {
	public:
	// 移动拷贝用
	Slice()= default;
	Slice(Slice const&) = delete;
	Slice& operator=(Slice const&) = delete;
	Slice(Slice && slice)  noexcept {move_from(slice);};
	Slice& operator=(Slice&& other)  noexcept {
		if (this != &other) {
			move_from(other);
		}
		return *this;
	}
	// 获得切片
	Slice(MemoryPool* pool, const size_t capacity) {
		auto result = pool->allocate(capacity);
		data_ = static_cast<uint8_t *>(result.ptr);
		capacity_ = result.capacity;
		offset_ = 0;
		length_ = 0;
		from_pool_ = result.from_pool;
		owned_ = true;
		pool_ = pool;
	};

	// 非拥有视图：包装外部内存（如 conn.input_ 中的内联 body），不参与释放
	[[nodiscard]] static Slice view(uint8_t* data, const size_t len) {
		Slice s;
		s.data_      = data;
		s.capacity_  = len;
		s.offset_    = 0;
		s.length_    = len;
		s.from_pool_ = false;
		s.pool_      = nullptr;
		s.owned_     = false; // 非拥有
		return s;
	}

	// 创建子切片
	[[nodiscard]] Slice sub_slice(const size_t off, const size_t len) const {
		assert(off + len <= length_);
		Slice s;
		s.data_      = data_;
		s.capacity_  = capacity_;
		s.offset_    = offset_ + off;
		s.length_    = len;
		s.from_pool_ = false;
		s.pool_      = nullptr;
		s.owned_     = false; // 非拥有
		return s;
	}

	struct RawSlice {
		uint8_t* data;
		size_t   capacity;
		bool     from_pool;
	};
	// 释放所有权
	RawSlice detach() {
		RawSlice raw{data_, capacity_, from_pool_};
		data_ = nullptr;
		capacity_ = 0;
		offset_ = 0;
		length_ = 0;
		owned_ = false;
		return raw;
	}

	~Slice() {
		release();
	}
	// ---- 数据访问 ----
	const uint8_t* data() const { return data_ ? data_ + offset_ : nullptr; }
	uint8_t*       writable_data() { return data_ ? data_ + offset_ : nullptr; }
	size_t         length() const { return length_; }
	size_t         capacity() const { return capacity_; }
	bool           empty() const { return length_ == 0; }
	bool           valid() const { return data_ != nullptr; }

	void set_length(const size_t len) {
		assert(offset_ + len <= capacity_);
		length_ = len;
	}

	// 追加数据
	size_t append(const void* src, const size_t len) {
		size_t avail = capacity_ - offset_ - length_;
		size_t to_copy = (len < avail) ? len : avail;
		std::memcpy(data_ + offset_ + length_, src, to_copy);
		length_ += to_copy;
		return to_copy;
	}





private:
	void move_from(Slice& other) {
		data_      = other.data_;
		capacity_  = other.capacity_;
		offset_    = other.offset_;
		length_    = other.length_;
		from_pool_ = other.from_pool_;
		pool_      = other.pool_;
		owned_     = other.owned_;
		// 清空 other
		other.data_  = nullptr;
		other.owned_ = false;
	}
	void release() {
		if (data_ && owned_ && pool_) {
			pool_->deallocate(data_, capacity_, from_pool_);
		}
		data_ = nullptr;
	}

	uint8_t*    data_      = nullptr; // 数据指针
	size_t      capacity_  = 0; // 切片长度
	size_t      offset_    = 0; // 偏移（子切片会使用）
	size_t      length_    = 0; // 数据长度
	bool        from_pool_ = false; // 是否来自内存池
	bool        owned_     = false; // 是否拥有所有权
	MemoryPool* pool_      = nullptr; // 线程池指针
};
}