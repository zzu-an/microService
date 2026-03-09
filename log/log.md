```c++
template <typename ... Args>
	void WriteLogImplTest(
		std::tm now,
		const char* level,
		const char* trace_id,
		const std::string& path_info,
		const char* fmt,
		Args ... args) {
		// 先判断原数据长度
		bool except_st = false;

		/*
		 * st.value ?= except_st
		 * false:
		 *		- 不相等
		 *		- 小概率(相等)
		 * true:（这个返回值才有使用意义）
		 *		- 相等
		 */

		while (!st.compare_exchange_weak(except_st,true,std::memory_order_acquire)) {
			except_st = false;// 也就是except_st一直是false ，除非st一定是false 否则自旋
		}
		std::cout<<fmt::format("[{}|{:>5.5}|{:>8.8}|{}]",now,level,trace_id,path_info);
		std::cout<<fmt::format(fmt,std::forward<Args>(args)...);
		st.store(false,std::memory_order_release);
	}

```