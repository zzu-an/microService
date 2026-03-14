/************************************************************************
 * 文件名：atomBase.h
 * 描述：
 *
 * 接口：
 *   - None
 ************************************************************************/
#pragma once



#include "atomDefine.hh"

#include "../coro/future/future.hh"
#include "../service/task.hh"
#include "../pool/memory/slice.hh"
using namespace coro;


template<typename T>
class AtomBase {
public:
	virtual ~AtomBase() = default;

	AtomBase() {
		init();
	}


	virtual void init(){}
	/*
	 * -1:表示任意
	 * >=0:就是索引
	 */
	int thread_id;
};