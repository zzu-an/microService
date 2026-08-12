/************************************************************************
* 文件名：Try.hh
 *
 * 描述：
 *   - 结果的返回类型的统一封装
 * 接口：
 *   - None
 ************************************************************************/
#pragma once
#include <exception>
#include <functional>
#include <type_traits>
#include <utility>
#include <variant>

#include "util/common.hh"
#include "util/commonMicro.hh"
#include "util/unit.hh"

template<typename T>
class Try;

template<>
class Try<void>;


template<typename T>
class Try {
    static_assert(
        !std::is_same_v<T,std::exception_ptr>,
        "Try<exception_ptr> is not supported."
    );

    static_assert(
        !std::is_same_v<T,std::monostate>,
        "Try<monostate> is not supported."
    );
public:
    Try()=default;
    Try(std::exception_ptr error) : _value(error) {}

    ~Try()=default;

    template<typename T2=T>
    Try(std::enable_if_t<std::is_same_v<Unit,T2>,const Try<void>&> other) {
        /*
         * 这里只允许void类型 进行拷贝构造
         * 为什么需要 <typename T2 = T>？（默认模板参数）  因为enable_if_t必须用于模板推导中
         *  - 如果没有模板T2 推理直接报错
         *  - 如果有模板T2 推理失败 模板不生成而已
        */
        if (other.hasError()) {
            _value.template emplace<std::exception_ptr>(other._error);
        } else {
            _value.template emplace<T>();
        }
    }
    Try(const Try&) = delete;
    Try& operator=(const Try&) = delete;
    Try& operator=(std::exception_ptr error) {
        if (std::holds_alternative<std::exception_ptr>(_value) &&
            std::get<std::exception_ptr>(_value) == error) {
            return *this;
            }
        _value.template emplace<std::exception_ptr>(error);
        return *this;
    }


    Try(Try&& other) = default;
    /*
     * std::is_constructible_v<T,U...>: 能否用U...参数 构造T类型
     * std::variant(std::in_place_type<T>,std::forward<U>(v)...) 就地构造类型,参数
     */
    template<typename ... U>
    Try(U&& ... v) requires std::is_constructible_v<T,U...>
        :_value(std::in_place_type<T>,std::forward<U>(v)...){}
public:
    constexpr bool available() const noexcept {
        /*
         * 判断_value类型 是否 包含 std::monostate
         */
        return !std::holds_alternative<std::monostate>(_value);
    }

    constexpr bool hasError() const noexcept {
        return std::holds_alternative<std::exception_ptr>(_value);
    }

    /*
     * [函数返回值类型] [函数名](函数参数) [函数限定名]
     * 这个限定名是什么样的对象可以调用这个函数
     *
     * const T& func() const&
     *  - 调用者: const 左值对象
     *  - 返回值: 只读对象左值
     *
     * T&& func &&
     *  - 调用者: 右值(std::move对象 / 临时对象)
     *  - 返回值: 右值
     */


    const T& value() const& {
        checkHasTry();
        return std::get<T>(_value);
    }
    T& value() & {
        checkHasTry();
        return std::get<T>(_value);
    }
    T&& value() && {
        checkHasTry();
        return std::move(std::get<T>(_value));
    }

    const T&& value() const&& {
        checkHasTry();
        return std::move(std::get<T>(_value));
    }

    template<typename ...  Args>
    T& emplace(Args&&  ... args) {
        /*
         * 首先这个函数作用就是：_value.emplace<T>(std::forward<Args>(args)...);
         * 为什么多个template:
         * 由于_value是模板函数 意味着编译器无法确定_value的具体类型 导致有解析歧义：
         *  - 模板函数: _value.emplace<T>()
         *  - 成员变量: (_value.emplace < T) > ()
         */
        return _value.template emplace<T>(std::forward<Args>(args)...);
    }

    void setException(std::exception_ptr error) {
        if (std::holds_alternative<std::exception_ptr>(_value) &&
            std::get<std::exception_ptr>(_value) == error) {
            return;
            }
        _value.template emplace<std::exception_ptr>(error);
    }

    [[nodiscard]] std::exception_ptr getException() const {
        logicAssert(std::holds_alternative<std::exception_ptr>(_value),
                    "Try object do not has an error");
        return std::get<std::exception_ptr>(_value);
    }

    AS_INLINE void checkHasTry() const {
        if (std::holds_alternative<T>(_value))
            AS_LIKELY { return; }
        else if (std::holds_alternative<std::exception_ptr>(_value)) {
            std::rethrow_exception(std::get<std::exception_ptr>(_value));
        } else if (std::holds_alternative<std::monostate>(_value)) {
            throw std::logic_error("Try object is empty");
        } else {
            assert(false);
        }
    }


public:
    // 这个运算符允许对象被当作 Try<void> 类型使用。 也就是实现了 Try<T> -> Try<void>
    operator Try<void>() const;

private:
    std::variant<std::monostate,T,std::exception_ptr> _value;
private:
    friend Try<Unit>;
};

template<>
class Try<void> {
public:
    Try() = default;

    explicit Try(std::exception_ptr error) : _error(std::move(error)) {}
    Try& operator=(std::exception_ptr error) {
        _error = std::move(error);
        return *this;
    }

    Try(Try&& other)  noexcept : _error(std::move(other._error)) {}
    Try& operator=(Try&& other)  noexcept {
        if (this != &other) {
            std::swap(_error, other._error);
        }
        return *this;
    }
public:
    void value() {
        if (_error) {
            std::rethrow_exception(_error);
        }
    }

    bool hasError() const { return _error.operator bool(); }

    void setException(std::exception_ptr error) { _error = std::move(error); }
    std::exception_ptr getException() const { return _error; }


private:
    std::exception_ptr _error;
private:
    friend Try<Unit>;
};


template<typename T>
Try<T>::operator Try<void>() const {
    if (hasError()) {
        return Try<void>(getException());
    }
    return {};
}

/*
 * 给编译器一个规则 让他知道 Try a(10) -自动转换-> Try<int> a(10) 然后进行后面的初始化工作
 * 不会生成代码 只是一种约定 ：如果看到 Try(x)，就把 decltype(x) 拿出来作为类模板参数。
 */
template <class T>
Try(T) -> Try<T>;


/// 通过函数f(args)生成Try对象
template<typename F,typename ... Args>
auto makeTryCall(F&& f,Args&& ... args) {
    using T = std::invoke_result_t<F,Args ...>;
    try {
        if constexpr(std::is_void_v<T>) {
            std::invoke(std::forward<F>(f), std::forward<Args>(args)...);
            return Try<void>();
        }else {
            return Try<T>(
                    std::invoke(std::forward<F>(f), std::forward<Args>(args)...)
                );
        }
    }catch (...) {
        return Try<T>(std::current_exception());
    }
}

inline std::string exceptionToString(std::exception_ptr eptr) {

    if (!eptr) {
        return {};
    }

    try {
        std::rethrow_exception(eptr);
    } catch (const std::exception& e) {
        return e.what();
    } catch (...) {
        return "Unknown non-std exception";
    }

}