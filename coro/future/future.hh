/************************************************************************
 * 文件名：coco.h
 * 描述：这个是单线程协程调度器的实现文件
 *
 * 接口：
 *   - None
 ************************************************************************/
#pragma once
#include <optional>

#include "../executor/schedule.hh"


namespace coro {

template<typename T>
struct future_t {
    struct promise_type {
        std::queue<std::coroutine_handle<>> join_awaiters;
        bool completed = false;
        std::exception_ptr exception = nullptr;

        std::optional<T> value; // 存返回值

        auto get_return_object() {
            return future_t{std::coroutine_handle<promise_type>::from_promise(*this)};
        }

        std::suspend_always initial_suspend() noexcept { return {}; }

        std::suspend_always final_suspend() noexcept {
            completed = true;
            while (!join_awaiters.empty()) {
                auto awaiter = join_awaiters.front();
                join_awaiters.pop();
                if (awaiter && !awaiter.done())
                    scheduler_t::instance().spawn(awaiter);
            }
            return {};
        }

        void return_value(T v) {
            value = std::move(v); // 存储返回值
        }

        void unhandled_exception() {
            exception = std::current_exception();
        }

        auto yield_value(manual_sched_t) noexcept { return std::suspend_always{}; }
        auto yield_value(auto_sched_t) noexcept {
            auto handle = std::coroutine_handle<promise_type>::from_promise(*this);
            scheduler_t::instance().spawn(handle);
            return std::suspend_always{};
        }
    };

    struct join_awaiter {
        future_t* coro;
        join_awaiter(future_t* c) : coro(c) {}

        bool await_ready() const noexcept {
            return !coro->handle || coro->handle.done() || coro->handle.promise().completed;
        }

        void await_suspend(std::coroutine_handle<> handle) noexcept {
            if (coro->handle && !coro->handle.promise().completed)
                coro->handle.promise().join_awaiters.push(handle);
        }

        T await_resume() { // 返回值
            if (coro->handle && coro->handle.promise().exception)
                std::rethrow_exception(coro->handle.promise().exception);
            return std::move(coro->handle.promise().value.value());
        }
    };

    join_awaiter join() { return join_awaiter{this}; }

    void resume() { scheduler_t::instance().spawn(handle); }

    explicit future_t(std::coroutine_handle<promise_type> h) : handle(h) {}
    future_t() = default;

    ~future_t() {
        if (handle) handle.destroy();
    }

    future_t(const future_t&) = delete;
    future_t& operator=(const future_t&) = delete;

    future_t(future_t&& other) noexcept : handle(std::exchange(other.handle, {})) {}
    future_t& operator=(future_t&& other) noexcept {
        if (this != &other) {
            if (handle) handle.destroy();
            handle = std::exchange(other.handle, {});
        }
        return *this;
    }

    std::coroutine_handle<promise_type> handle = nullptr;
};


template<>
struct future_t<void> {
	// promise实现
	struct promise_type {
		std::queue<std::coroutine_handle<>> join_awaiters;
		bool completed = false;
		std::exception_ptr exception = nullptr;


		auto get_return_object() {
			return future_t{std::coroutine_handle<promise_type>::from_promise(*this)};
		}



		std::suspend_always initial_suspend() noexcept{return {};}

		std::suspend_always final_suspend()noexcept {
			SLOG<<"开始final_suspend";
			completed = true;

			// 这里只是加入 但是没有立即执行 他通过调用前后顺序模拟了join的操作
			while (!join_awaiters.empty()) {
				auto awaiter = join_awaiters.front();
				join_awaiters.pop();
				if (awaiter && !awaiter.done()) {
					scheduler_t::instance().spawn(awaiter);
				}
			}
			return {};
		}
		void return_void(){}
		// std::optional<T>
		// void return_value(long x) {throw std::runtime_error("没有实现");} // 用一个变量储存
		void unhandled_exception() {
			SLOG<<"发生异常了";
			exception = std::current_exception();
		}

		auto yield_value(manual_sched_t) noexcept {
			return std::suspend_always{};
		}

		auto yield_value(auto_sched_t) noexcept {
			auto handle = std::coroutine_handle<promise_type>::from_promise(*this);
			scheduler_t::instance().spawn(handle);
			return std::suspend_always{};
		}

	};

	struct join_awaiter {
		future_t* coro;
		join_awaiter(future_t* c):coro(c) {}

		// 如果promise不存在 直接就绪 不阻塞
		bool await_ready() const noexcept {
			if (coro->handle)
				SLOG<<"当前协程是否完成:"<<coro->handle.done() <<"  "<< coro->handle.promise().completed;
			return !coro->handle || coro->handle.done() || coro->handle.promise().completed;
		}

		// 这里的handle是co_await的协程 coro->handle是等待协程的句柄
		void await_suspend(std::coroutine_handle<> handle) noexcept {


			if (coro->handle && !coro->handle.promise().completed) {
				SLOG<<"加入句柄"<<handle.address() << "在"<<coro->handle.address()<<"句柄的协程帧中";
				coro->handle.promise().join_awaiters.push(handle);
			}

		}

		void await_resume() {
			if (coro->handle && coro->handle.promise().exception) {
				std::rethrow_exception(coro->handle.promise().exception);
			}
		}
	};

	void resume() {
		return scheduler_t::instance().spawn(handle);
	}

	join_awaiter join() {
		return join_awaiter{this};
	}

	explicit future_t(std::coroutine_handle<promise_type> h):handle(h){}
	future_t()=default;


	~future_t() {
		if (handle) {
			SLOG<<"future被释放了";
			handle.destroy();
		}
	}

	future_t(const future_t&) = delete;
	future_t& operator=(const future_t&) = delete;

	future_t(future_t&& other) noexcept:handle(std::exchange(other.handle,{})){}
	future_t& operator=(future_t&& other)noexcept {
		if (this!=&other) {
			if (handle)handle.destroy();
			handle = std::exchange(other.handle,{});
		}
		return *this;
	}

	std::coroutine_handle<promise_type> handle = nullptr;
};




//
// /**************************** 异步封装 ************************************/
// template<typename F>
// requires std::is_same_v<std::invoke_result_t<F>, future_t>
// future_t async(F&& fn) {
// 	auto coro = fn();
// 	coro.resume();
// 	return coro;
// }
//
// template<typename F>
// requires std::is_same_v<std::invoke_result_t<F>, void>
// future_t async(F&& fn) {
// 	fn();
// 	return future_t{};
// }
//
// template<typename F>
// future_t& async(F& coro) {
// 	coro.resume();
// 	return coro;
// }
//
// template<typename F>
// future_t async(F&& coro) {
// 	coro.resume();
// 	return coro;
// }

}
