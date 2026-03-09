/************************************************************************
 * 文件名：atomBase.h
 * 描述：
 *
 * 接口：
 *   - None
 ************************************************************************/
#pragma once
#include <functional>

#include "../coro/future/future.hh"
#include "../service/task.hh"
#include "../pool/memory/slice.hh"
using namespace coro;


#define REGISTER ftbs.push_back()

class AtomBase {
public:
	AtomBase() {
		init();
	}

	[[Route("mi",1)]]
	future_t Test(TaskContext& task_context,mem::Slice slice);



	virtual void init()=0;

	static std::vector<std::function<future_t(TaskContext& task_context,mem::Slice slice)>> ftbs;
	/*
	 * -1:表示任意
	 * >=0:就是索引
	 */
	int thread_id;
};