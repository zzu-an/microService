/************************************************************************
 * 文件名：move_only_function.hh
 *
 * 描述：
 *   - 由于std::function输入对象必须可以拷贝 但是std::unique_ptr与coroutine_handle不能拷贝
 *     所以实现了这个move_only_function 要求对象必须可以移动
 *   - 支持匿名函数构造 与 转换
 * 接口：
 *   - None
 ************************************************************************/
#pragma once
#include <functional>
#include <type_traits>

template<typename Signature>
class move_only_function;




/*
 * 首先实现模板判断：
 * RetType类型 是否能够类型转换为 WantType类型
 *
 * 主模板:
 * template<typename T>
 * struct B{};
 * 等价写法:
 * template<typename T>
 * struct B<T>{}; 但是等价写法不能被编译通过 因为这种写法必须是 偏特化的写法
 *
 * 偏特化版本不能携带默认参数！！！
 */

/// 主模板
template<typename RetType,typename WantType,bool = std::is_void_v<WantType>,typename = void>
struct RetTypeCheck : std::false_type{};


/*
 * 这里 typename RetType::type 需要加template是因为，不知道怎么解析；
 * - static Class::var;
 * - using type = xx;
 */
/// 偏特化模板1 : WantType是void类型(想要返回值为void 意味着你返回什么类型都行)
template<typename RetType,typename WantType>
struct RetTypeCheck<RetType,WantType,true,std::void_t<typename RetType::type>> : std::true_type{};

/// 偏特化模板2: WantType不为void,此时需要知道是否能互相 **隐式** 转换
template<typename RetType,typename WantType>
struct RetTypeCheck<RetType,WantType,false,std::void_t<typename RetType::type>> : std::true_type {
    static RetType::type S_get();

    template<typename T>
    static void S_conv(T); // 转换函数

    // 让 RetType作为函数输入 WantType作为参数类型
    template<typename T,typename = decltype(S_conv<T>(S_get()))>
    static std::true_type S_test(int);

    template<typename T>
    static std::false_type S_test(...);
public:
    using type = decltype(S_test<WantType>(1));
};

class _undefined_class;

// _no_copy_types提供了一个内存区域，可以容纳以下指针，并满足大小和对齐要求
union _no_copy_types {
    void* _m_object;
    const void* _m_const_object;
    void (*_m_function_pointer)();
    void (_undefined_class::*_m_member_pointer)();
};

/* NOTE:
 * 这里必须通过 [[gnu::may_alias]] 告诉编译器不要做严格别名优化假设
void test() {
    // 1. 通过 char 数组存入一个 int
    int val = 42;
    memcpy(_m_pod_data, &val, sizeof(int));

    // 2. 取出这个 int（通过 static_cast<int*>）
    int& ref = *_m_access<int>();

    // 3. 再次通过 char 数组修改内存（比如清理或重置）
    _m_pod_data[0] = 0;

    // 4. 读取 ref
    std::cout << ref;
}
这里ref可能看不到_m_pod_data的修改 因为编译器认为 同一个地址不会有两个类型的指针

也就是 不同类型同时修改同一块内存 可能不会同步 需要屏障
 */
union [[gnu::may_alias]] _any_data {
    // 通过 _no_copy_types 强制对齐，因为char的对齐长度是1
    _no_copy_types _m_unused;
    char _m_pod_data[sizeof(_no_copy_types)];

    void* _m_access() {
        return &_m_pod_data[0];
    }
    [[nodiscard]] const void* _m_access() const { return &_m_pod_data[0]; }

    template <typename T>
    T& _m_access() {
        return *static_cast<T*>(_m_access());
    }

    template <typename T>
    const T& _m_access() const {
        return *static_cast<const T*>(_m_access());
    }
};

enum class _manager_operation : uint8_t {
    _destroy_functor,
};

/*
 * NOTE:
 * 小对象优化
 * 成员函数不占用内存空间的尺寸
 * lambal对象有三个部分组成：
 * 1. 数据缓冲区  <=16B
 * 2. invoker指针（实现函数operator()的调用） 8B
 * 3. manager指针 负责处理 对于struct的 复制 克隆 销毁 8B
 */

class _function_base {
public:
    static constexpr size_t _m_max_size = sizeof(_no_copy_types);
    static constexpr size_t _m_max_align = alignof(_no_copy_types);
    template<typename Functor>
    class _base_manager {
    protected:
        static const bool _stored_locally =
                std::is_trivially_copyable_v<Functor> &&
                sizeof(Functor) <= _m_max_size &&
                alignof(Functor) <= _m_max_align &&
                (_m_max_align % alignof(Functor) == 0);
        using _local_storage = std::integral_constant<bool, _stored_locally>;

        static Functor *_m_get_pointer(const _any_data &_source) {
            if constexpr (_stored_locally) {
                // 栈分配
                /**
                 * NOTE:
                 * 首先这里返回引用的原因：
                 * 1 指针是不明确的 可能为空 ，而且解释性不强
                 * 2 返回引用 明确表明 对象存在 而且 是 T 类型
                 *
                 * 其次这里使用 std::addressof的原因：
                 * 防止 类重载了 & 运算符
                 */
                const Functor &f = _source._m_access<Functor>();
                return const_cast<Functor *>(std::addressof(f));
            }
            // 这里储存的堆指针
            return _source._m_access<Functor *>();
        }

        static void _m_destroy(_any_data &_victim,
                               /*Local Storage*/ std::true_type) {
            _victim._m_access<Functor>().~Functor();
        }

        static void _m_destroy(_any_data &_victim,
                               /*Local Storage*/ std::false_type) {
            delete _victim._m_access<Functor *>();
        }

    public:
        static void _m_manager(_any_data &_dest, const _any_data &_source, _manager_operation _op) {
            switch (_op) {
                case _manager_operation::_destroy_functor:
                    _m_destroy(_dest, _local_storage());
                    break;
            }
        }

        static void _m_init_functor(_any_data &_functor, Functor &&_f) {
            _m_init_functor(_functor, std::move(_f), _local_storage());
        }

        static void _m_init_functor(_any_data &_functor, const Functor &_f) {
            _m_init_functor(_functor, _f, _local_storage());
        }

        template<typename Signature>
        static bool _m_not_empty_function(
            const move_only_function<Signature> &f) {
            return static_cast<bool>(f);
        }

        template<typename T>
        static bool _m_not_empty_function(T *fp) {
            return fp != nullptr;
        }

        template<typename Class, typename T>
        static bool _m_not_empty_function(T Class::*mp) {
            return mp != nullptr;
        }

        template<typename T>
        static bool _m_not_empty_function(const T &) {
            return true;
        }

    private:
        static void _m_init_functor(_any_data &functor, Functor &&f,/*Local Storage*/ std::true_type) {
            ::new(functor._m_access()) Functor(std::move(f));
        }

        static void _m_init_functor(_any_data &functor, Functor &&f,/*heap Storage*/ std::false_type) {
            functor._m_access<Functor *>() = new Functor(std::move(f));
        }

        static void _m_init_functor(_any_data &functor, const Functor &f,/*Local Storage*/ std::true_type) {
            ::new(functor._m_access()) Functor(f);
        }

        static void _m_init_functor(_any_data &functor, const Functor &f,/*heap Storage*/ std::false_type) {
            functor._m_access<Functor *>() = new Functor(f);
        }
    };

    _function_base():_m_manager(nullptr){}
    ~_function_base() {
        if (_m_manager) {
            _m_manager(_m_functor, _m_functor,
                       _manager_operation::_destroy_functor);
        }
    }
    bool _m_empty() const { return !_m_manager; }

    using manager_type = void(*)(_any_data&, const _any_data&,
                                  _manager_operation);

    _any_data _m_functor;
    manager_type _m_manager;
};

/// 主模板 没有实现 如果被匹配会报错
template <typename Signature, typename Functor>
class FunctionHandler;

/// 主要用来解析std::function模板
template<typename Res,typename Functor,typename ... ArgTypes>
class FunctionHandler<Res(ArgTypes...),Functor>:public _function_base::_base_manager<Functor> {
    using BaseType = _function_base::_base_manager<Functor>;
public:
    static void _m_manager(_any_data& _dest, const _any_data& _source,
                           _manager_operation _op) {
        return BaseType::_m_manager(_dest, _source, _op);
    }

    static Res _m_invoke(const _any_data& _functor,ArgTypes&& ... _args) {
        if constexpr(std::is_same_v<Res,void>) {
            std::invoke(*BaseType::_m_get_pointer(_functor),std::forward<ArgTypes>(_args)...);
        }else {
            return std::invoke(*BaseType::_m_get_pointer(_functor),
                               std::forward<ArgTypes>(_args)...);
        }
    }
};

/// 全特化 处理空状态 std::function 在没有绑定任何 Lambda 时（即 f = nullptr 或默认构造），它内部是没有 Functor 的。此时如果调用内存管理器，就会实例化 FunctionHandler<void, void>。
template <>
class FunctionHandler<void, void> {
public:
    static void _m_manager(_any_data&, const _any_data&, _manager_operation) {
        return;
    }
};


template <typename RetType, typename  ... ArgTypes>
class move_only_function<RetType(ArgTypes ...)> : private _function_base {

    template<typename Func,typename Res2 = std::invoke_result<Func,ArgTypes...>>
    struct NotMoveOnlyCallable : public RetTypeCheck<Res2,RetType>::type{};

    template <typename T>
    struct NotMoveOnlyCallable<move_only_function, T> : public std::false_type {};

    template<typename T>
    struct IsCStyleFunction : public std::false_type{};

    template<typename Ret,typename ... Args>
    struct IsCStyleFunction<Ret(&)(Args...)> : public std::true_type{};

    template <typename Cond, typename T>
    using Requires = std::enable_if_t<Cond::value, T>;
public:

    using result_type = RetType;

    move_only_function() noexcept : _function_base() {}
    move_only_function(std::nullptr_t) noexcept : _function_base() {}

    move_only_function(const move_only_function&) = delete;

    move_only_function(move_only_function&& other) noexcept : _function_base() {
        other.swap(*this);
    }

    template<
        typename Functor,
        typename = Requires<std::negation<std::is_same<std::remove_reference_t<Functor>,move_only_function>>,void>,
        typename = Requires<std::negation<IsCStyleFunction<Functor>>,void>,
        typename = Requires<NotMoveOnlyCallable<Functor>,void>
    >
    move_only_function(Functor&& f) : _function_base() {
        using Handler = FunctionHandler<RetType(ArgTypes...),std::remove_reference_t<Functor>>;
        if (Handler::_m_not_empty_function(f)) {
            Handler::_m_init_functor(_m_functor,std::forward<Functor>(f));
            _m_invoker = &Handler::_m_invoke;
            _m_manager = &Handler::_m_manager;
        }
    }

    template<typename Res,typename ... Args>
    move_only_function(Res (&f)(Args ...)):_function_base() {
        using Handler =
            FunctionHandler<RetType(ArgTypes...), Res (*)(Args...)>;
        if (Handler::_m_not_empty_function(&f)) {
            Handler::_m_init_functor(_m_functor, &f);
            _m_invoker = &Handler::_m_invoke;
            _m_manager = &Handler::_m_manager;
        }
    }

    move_only_function& operator=(const move_only_function&) = delete;

    move_only_function& operator=(move_only_function&& other) noexcept {
        move_only_function(std::move(other)).swap(*this);
        return *this;
    }

    move_only_function& operator=(std::nullptr_t) noexcept {
        if (_m_manager) {
            _m_manager(_m_functor, _m_functor,
                       _manager_operation::_destroy_functor);
            _m_manager = nullptr;
            _m_invoker = nullptr;
        }
        return *this;
    }

    template <typename Functor>
    Requires<NotMoveOnlyCallable<typename std::decay<Functor>::type>,
             move_only_function&>
    operator=(Functor&& f) {
        move_only_function(std::forward<Functor>(f)).swap(*this);
        return *this;
    }

    void swap(move_only_function& other) noexcept {
        std::swap(_m_functor, other._m_functor);
        std::swap(_m_manager, other._m_manager);
        std::swap(_m_invoker, other._m_invoker);
    }

    explicit operator bool() const noexcept { return !_m_empty(); }

    RetType operator()(ArgTypes... _args) const {
        if (_m_empty()) {
            throw std::bad_function_call();
        }
        return _m_invoker(_m_functor, std::forward<ArgTypes>(_args)...);
    }

    using InvokerType = RetType (*)(const _any_data&, ArgTypes&&...);
    InvokerType _m_invoker;
};



template <typename>
struct _move_only_function_guide_helper {};

template <typename Res, typename T, typename... Args>
struct _move_only_function_guide_helper<Res (T::*)(Args...)> {
    using type = Res(Args...);
};

template <typename Res, typename T, typename... Args>
struct _move_only_function_guide_helper<Res (T::*)(Args...)&> {
    using type = Res(Args...);
};

template <typename Res, typename T, typename... Args>
struct _move_only_function_guide_helper<Res (T::*)(Args...) const> {
    using type = Res(Args...);
};

template <typename Res, typename T, typename... Args>
struct _move_only_function_guide_helper<Res (T::*)(Args...) const&> {
    using type = Res(Args...);
};


template <
    typename Functor,
    typename Signature = typename _move_only_function_guide_helper<
        decltype(&Functor::operator())>::type>
move_only_function(Functor) -> move_only_function<Signature>;


template <typename Res, typename... Args>
inline void swap(move_only_function<Res(Args...)>& _x,
                 move_only_function<Res(Args...)>& _y) noexcept {
    _x.swap(_y);
}

template <typename Res, typename... Args>
inline bool operator==(const move_only_function<Res(Args...)>& f,
                       std::nullptr_t) noexcept {
    return !static_cast<bool>(f);
}