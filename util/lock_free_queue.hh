/************************************************************************
 * 文件名：lock_free_queue.h
 * 描述：
 *
 * 接口：
 *   - None
 ************************************************************************/
#pragma once
#include <atomic>
#include <unistd.h>
#include "../pool/memory/object_pool.hh"

template<class T>
struct Node {
	T v{};
	std::atomic<Node<T>*> next;

	Node() =default;

	explicit Node(const T& val) : v(val), next(nullptr) {}

	explicit Node(T&& val) : v(std::move(val)), next(nullptr) {}
};

/*
 * mpsc采用链表 而不是数组 是因为多生产者 用数组 会竞争数组索引！！！
 */
// template<typename T>
// class MpscQueue {
// public:
// 	MpscQueue() {
//
// 		auto* dummy = allocator_.create<Node<T>>();
// 		head_ = dummy;
// 		tail_.store(dummy,std::memory_order_relaxed);
// 	}
//
// 	void push(T& value) {
// 		size_++;
// 		auto* node = allocator_.create<Node<T>>(value);
// 		auto* old_value = tail_.exchange(node,std::memory_order_relaxed);
// 		old_value->next.store(node,std::memory_order_release);
// 	}
//
// 	void push(T&& value) {
// 		size_++;
// 		auto* node = allocator_.create<Node<T>>(std::move(value));
// 		auto* old_value = tail_.exchange(node,std::memory_order_relaxed);
// 		old_value->next.store(node,std::memory_order_release);
// 	}
//
// 	bool pop(T& out) {
// 		auto* node = head_->next.load(std::memory_order_acquire);
// 		if (!node) return false;
// 		size_--;
// 		out = std::move(node->v);
// 		allocator_.destroy(head_);
// 		head_ = node;
// 		return true;
// 	}
//
// 	template<typename Fn>
// 	void drain_all(Fn fn) {
// 		T value;
// 		while (pop(value)) {
// 			fn(value);
// 		}
// 	}
//
// public:
// 	size_t size_;
// 	Node<T> * head_;
// 	mem::ObjectPool allocator_{sizeof(Node<T>),1024,};
// 	alignas(64) std::atomic<Node<T>*> tail_;
// };

template<typename T>
class MpscQueue {
public:
    MpscQueue() {
        auto* dummy = allocator_.create();
        head_ = dummy;
        tail_.store(dummy, std::memory_order_relaxed);
    }

    ~MpscQueue() {
        T value{};
        while (pop(value)) {}

        allocator_.destroy(head_);
        head_ = nullptr;
    }

    void push(const T& value) {
        auto* node = allocator_.create(value);

        auto* previous =
            tail_.exchange(node, std::memory_order_acq_rel);

        previous->next.store(node, std::memory_order_release);
        size_.fetch_add(1, std::memory_order_relaxed);
    }

    void push(T&& value) {
        auto* node = allocator_.create(std::move(value));

        auto* previous =
            tail_.exchange(node, std::memory_order_acq_rel);

        previous->next.store(node, std::memory_order_release);
        size_.fetch_add(1, std::memory_order_relaxed);
    }

    bool pop(T& out) {
        Node<T>* next =
            head_->next.load(std::memory_order_acquire);

        if (!next) {
            return false;
        }

        out = std::move(next->v);

        Node<T>* previous = head_;
        head_ = next;

        allocator_.destroy(previous);
        size_.fetch_sub(1, std::memory_order_relaxed);

        return true;
    }

    template<typename Fn>
    void drain_all(Fn fn) {
    	T value;
    	while (pop(value)) {
    		fn(value);
    	}
    }

private:
    std::atomic<std::size_t> size_{0};

    // 只能由消费线程修改。
    Node<T>* head_{nullptr};

    // 生产者共同修改。
    alignas(64) std::atomic<Node<T>*> tail_{nullptr};

    mem::ConcurrentObjectPool<Node<T>, 1024, 64> allocator_;
};

// template<typename T>
// class MpscQueue {
// public:
// 	MpscQueue() {
// 		auto dummy = new Node<T>();
// 		head_ = dummy;
// 		tail_.store(dummy,std::memory_order_relaxed);
// 	}
//
// 	void push(const T& data) {
// 		LOG<<"调用push&";
// 		auto* node = new Node<T>(data);
// 		auto* old_node = tail_.exchange(node,std::memory_order_relaxed);
// 		old_node->next.store(node,std::memory_order_release);
// 		size_++;
// 	}
//
// 	void push(T&& data) {
// 		LOG<<"调用push&&";
// 		auto* node = new Node<T>(std::move(data));
// 		auto* old_node = tail_.exchange(node,std::memory_order_relaxed);
// 		old_node->next.store(node,std::memory_order_release);
// 		size_++;
// 	}
//
//
//
// 	// 注意node全局最初是共享的 没人能直接修改
// 	using Fn =std::function<void(T&)>;
// 	bool drain_all(Fn fn) {
// 		// 现在直接拿出来了
//
// 		Node<T>* list = head_->next.exchange(nullptr,std::memory_order_acquire);
// 		tail_.exchange(head_,std::memory_order_acq_rel);// acquire同步
// 		if (!list)return false;
// 		auto* dummy = new Node<T>();
// 		dummy->next.store(list,std::memory_order_relaxed);
// 		T t_node;
// 		while (pop(dummy,t_node)) {
// 			// 返回的t_node 然后进行处理吧
// 			fn(t_node);
// 		}
// 		delete dummy;
// 		return true;
// 	}
//
// 	// 这里不加引用 out只是副本 你修改副本无法同步
// 	// 如果你想用指针修改 直接把指针指向的值给换了
// 	// NOTE: 这个代码不能被外部调用 这个方法没有实现线程安全
// 	bool pop(Node<T>* &head,T& out) {
// 		auto* node = head->next.load(std::memory_order_relaxed);
// 		if (!node) return false;
// 		out = std::move(node->v); // move 代替指针
// 		delete head;
// 		head = node;
// 		size_--;
// 		return true;
// 	}
//
// public:
// 	size_t size_{0};
// 	/*
// 	 * NOTE:注意 这里tail_与head_是完全独立的，tail_只负责操作和连接
// 	 * Head_从来没跟tail_打过交集！
// 	 */
// 	// 这里的对齐是为了提高性能
// 	alignas(64) std::atomic<Node<T>*> tail_; // 不是用来同步的 只需要保证值是原子读取就行
// 	/*
// 	 * NOTE:这里必须是单线程操作Head_ 保证head_的指向是匹配的 否则head指向被修改 head_.next在此基础上同步就是笑话
// 	 */
// 	alignas(64) Node<T>* head_;
// };





template<typename T,size_t N>
class SPSCQueue {
public:
	bool push(const T& v) {
		size_t t = tail.load(std::memory_order_relaxed);
		size_t next = (t + 1) % N;

		if (next == head.load(std::memory_order_acquire))
			return false; // full

		buffer[t] = v;

		tail.store(next, std::memory_order_release);

		return true;
	}

	bool pop(T& v) {
		size_t h = head.load(std::memory_order_relaxed);

		if (h == tail.load(std::memory_order_acquire))
			return false; // empty

		v = buffer[h];

		head.store((h + 1) % N, std::memory_order_release);

		return true;
	}

private:
	alignas(64) std::atomic<size_t> head{0}; // consumer
	alignas(64) std::atomic<size_t> tail{0}; // producer

	T buffer[N];

};

