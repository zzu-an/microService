/************************************************************************
 * 文件名：mpsc_queue.h
 * 描述：
 * 无锁队列不要存指针，不好处理所有权 存值；可以把指针嵌入结构体中
 * 接口：
 *   - None
 ************************************************************************/
#pragma once

#include <atomic>
#include <unistd.h>
template<class T>
struct Node {
	T v;
	std::atomic<Node<T>*> next;

	Node() : next(nullptr),v(nullptr) {}

	explicit Node(const T& val) : v(val), next(nullptr) {}

	explicit Node(T&& val) : v(std::move(val)), next(nullptr) {}
};

template<class T>
concept HasMembers = requires(T t)
{
	t.data_;
	t.current_pos_;
};
template<HasMembers T>
class MpscQueue {
public:
	MpscQueue() {
		auto dummy = new Node<T>();
		head_ = dummy;
		tail_.store(dummy,std::memory_order_relaxed);
	}

	void push_msg(const T& data) {
		auto* node = new Node<T>(data);
		auto* old_node = tail_.exchange(node,std::memory_order_relaxed);
		old_node->next.store(node,std::memory_order_release);
	}
	//
	void push_msg(T&& data) {
		auto* node = new Node<T>(std::move(data));
		auto* old_node = tail_.exchange(node,std::memory_order_relaxed);
		old_node->next.store(node,std::memory_order_release);
	}



	// 注意node全局最初是共享的 没人能直接修改
	using Fn =bool(*)(Node<T>);
	bool drain_all_msg(Fn fn) {
		// 现在直接拿出来了
		Node<T>* list = head_->next.exchange(nullptr,std::memory_order_acquire);
		if (!list)return false;
		T t_node;
		while (pop_msg(list,t_node)) {
			// 返回的t_node 然后进行处理吧
			fn(t_node);
		}
	}
private:
	// 这里不加引用 out只是副本 你修改副本无法同步
	// 如果你想用指针修改 直接把指针指向的值给换了
	// NOTE: 这个代码不能被外部调用 这个方法没有实现线程安全
	bool pop_msg(Node<T>* &head,T& out) {
		auto* node = head->next.load(std::memory_order_relaxed);
		if (!node) return false;
		out = std::move(node->v); // move 代替指针
		delete head;
		head = node;
		return true;
	}

public:
	/*
	 * NOTE:注意 这里tail_与head_是完全独立的，tail_只负责操作和连接
	 * Head_从来没跟tail_打过交集！
	 */
	// 这里的对齐是为了提高性能
	alignas(64) std::atomic<Node<T>*> tail_; // 不是用来同步的 只需要保证值是原子读取就行
	/*
	 * NOTE:这里必须是单线程操作Head_ 保证head_的指向是匹配的 否则head指向被修改 head_.next在此基础上同步就是笑话
	 */
	alignas(64) Node<T>* head_;

};


template<class T>
class Node_single_thread {
public:
	T v;
	Node_single_thread* next = nullptr;
	Node_single_thread(){}

	Node_single_thread(T&& v):v(v){}
};

template<class T>
class SpscQueue {
public:
	SpscQueue() {
		auto dummy = new Node_single_thread<T>();
		head_ = dummy;
		tail_ = head_;
	}

	~SpscQueue(){}

	void push_msg(T&& v) {
		auto new_node = new Node_single_thread<T>(std::move(v));
		head_->next = new_node;
		head_ = new_node;
	}

	void push_msg(T& v) {
		auto new_node = new Node_single_thread<T>(v);
		head_->next = new_node;
		head_ = new_node;
	}


	bool pop_msg(T& out) {
		if (!tail_->next)return false;
		out = std::move(tail_-> next->v);
		auto t_node = tail_;
		tail_ = tail_->next;
		delete t_node;
		return true;
	}

private:
	Node_single_thread<T>* tail_;
	Node_single_thread<T>* head_;
};