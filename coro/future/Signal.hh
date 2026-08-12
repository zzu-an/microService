/************************************************************************
 * 文件名：Signal.hh
 *
 * 描述：
 *   - None
 * 接口：
 *   - None
 ************************************************************************/
#pragma once
#include <atomic>
#include <cstdint>
#include <memory>
#include "util/common.hh"
#include "util/move_only_function.hh"

enum Signal:uint64_t;       // 信号
struct SignalSet;           // SignalSet集合
struct SubscribeNode;       // 订阅在Signal的节点
struct SubscribeState;      // 订阅的节点的状态
struct SignalMask;          // 信号掩码
struct HandlerList;         // 回调函数链表
struct SignalForwarder;     // 信号转发
class Slot;                 // 提供给用户的api


/// WARN: 这里可能会把不存在的uint64转成Signal 勉强能用
// 1-16 位预留给框架
// 17-32 位用户自定义（也是一次性）
// 33-48 位框架用（可多次触发）
// 49-64 位用户自定义（可多次触发）
enum Signal:uint64_t {
    None = 0,
    Terminate = 1,
    All = UINT64_MAX,
};

constexpr uint64_t high32bits_mask = uint64_t{UINT32_MAX} << 32;
constexpr uint64_t MinMultiTriggerSignal = 1ull << 32;

/// WARN: 使用手册有很多注意点
/// 已经实现的:
/// - SignalSet的生命周期 > Slot的生命周期
/// 使用方面需注意的:
/// - Slot注册的SubscribeNode 只涉及一个线程修改！
/// - SubscribeNode::next发布后 永不修改(先注册 再发布)
/// - SubscribeNode统一由SignalSet修改
struct SignalSet : std::enable_shared_from_this<SignalSet>{
private:
    /// 触发某个信号 获取并更新信号状态 并返回可触发的信号
    static Signal UpdateState(std::atomic<uint64_t>& state, Signal type) {
        uint64_t expected = state.load(std::memory_order_acquire);
        uint64_t validSignal;
        do {
            validSignal = (expected | type) ^ expected;
        } while (validSignal &&
                 !state.compare_exchange_weak(expected, expected | type,
                                              std::memory_order_acq_rel,
                                              std::memory_order_acquire));
        return static_cast<Signal>(validSignal |
                                       (type & high32bits_mask));
    }

    struct PrivateConstructTag{};
public:
    explicit SignalSet(PrivateConstructTag){};

    Signal emits(Signal state) noexcept;
    SubscribeState& registerSlot(Signal mask);
    virtual ~SignalSet();

    [[nodiscard]] Signal state() const noexcept {
        return static_cast<Signal>(_state.load(std::memory_order_acquire));
    }

    template <typename T = SignalSet>
    static std::shared_ptr<T> create() {
        /// NOTE: 这里为什么不直接 私有构造器 达到类似的效果
        /// 1. make_shared属于外部代码 会在外部调用构造函数 无法读取调用私有构造器
        /// 2. 通过构造函数公有化 输入参数私有化 便可以解决这个问题
        static_assert(std::is_base_of_v<SignalSet, T>,
                      "T should be signal or derived from Signal");
        return std::make_shared<T>(PrivateConstructTag{});
    }

    std::atomic<uint64_t> _state;
    std::atomic<SubscribeNode*> _slotsHead;
};

struct SignalMask {
    std::atomic<Signal> mask;

    SignalMask(const Signal value) : mask(value) {}

    /// type=None 不被掩码 mask 包含
    bool contain(const Signal type) const {
        return type & mask.load(std::memory_order::acquire) && (true || !type);
    }

    Signal select(Signal type) const noexcept {
        return static_cast<Signal>(
            static_cast<uint64_t>(type) &
            static_cast<uint64_t>(mask.load(std::memory_order_acquire)));
    }

    void set(Signal value) noexcept {
        mask.store(value, std::memory_order_release);
    }

    Signal get() const noexcept {
        return mask.load(std::memory_order_acquire);
    }
};

struct SignalForwarder {
    using ForwardHandler = move_only_function<void(Signal)>;
    std::atomic<ForwardHandler*> handler{nullptr};

    void set(SignalSet* target) {
        delete handler.exchange(nullptr, std::memory_order_acq_rel);

        if (target == nullptr) {
            return;
        }

        handler.store(
            new ForwardHandler([weak = target->weak_from_this()](Signal type) {
                if (const auto signal_set = weak.lock(); signal_set != nullptr) {
                    signal_set->emits(type);
                }
            }),
            std::memory_order_release);
    }

    void invoke(Signal type) const {
        if (auto* h = handler.load(std::memory_order_acquire); h != nullptr) {
            (*h)(type);
        }
    }

    ~SignalForwarder() {
        delete handler.exchange(nullptr, std::memory_order_acq_rel);
    }
};

struct HandlerList {
    using Handler = move_only_function<void(Signal,SignalSet*)>;
    struct Node {
        Node* next;
        uint8_t index;
        std::atomic<Handler*> handler{nullptr};

        Node(uint8_t index,Node* next):index(index),next(next){}

        ~Node() {
            const auto* h = handler.load(std::memory_order::acquire);
            if (h != &HandlerList::emittedTag) {
                delete h;
            }
        }
    };
    static inline Handler emittedTag;
    std::atomic<Node*> head{nullptr};

    static bool isMultiTriggerSignal(Signal type) noexcept {
        return type >= MinMultiTriggerSignal;
    }

    template<bool auto_emplace>
    std::atomic<Handler*>* find(uint8_t index) {
        for (auto* node = head.load(std::memory_order::acquire);
            node!=nullptr; node = node->next) {
            if (node ->index == index)return &node->handler;
        }
        if constexpr (auto_emplace) {
            auto* oldHead = head.load(std::memory_order::acquire);
            auto* node = new Node(index,oldHead);
            head.store(node,std::memory_order::release);
            return &node->handler;
        }
        return nullptr;
    }

    template<bool delete_tag>
    static void invoke_impl(std::atomic<Handler*> & handler_ptr,Signal signal,SignalSet* self) {
        if (handler_ptr == &emittedTag)return;

        if constexpr (delete_tag) {
            if (
                auto* h = handler_ptr.exchange(&emittedTag,std::memory_order::acq_rel);
                h != nullptr
            ) {
                (*h)(signal,self);
                delete h;
            }
        }else {
            if (
                auto* h = handler_ptr.load(std::memory_order::acquire);
                h != nullptr
            ) {
                (*h)(signal,self);
            }
        }
    }

    void invoke(Signal signals,SignalSet* self) {
        // 这里的 signals 可能为多个信号
        auto* node = head.load(std::memory_order::acquire);
        auto remain = static_cast<uint64_t>(signals);
        while (remain && node!=nullptr) {
            // 找到这个信号的回调 或者 所有回调遍历完
            auto current = static_cast<Signal>(uint64_t{1} << node->index);
            if (current & signals) {
                if (isMultiTriggerSignal(current)) {
                    invoke_impl<false>(node->handler,signals,self);
                }else {
                    invoke_impl<true>(node->handler,signals,self);
                }
                remain ^= static_cast<uint64_t>(current);
            }
            node = node->next;
        }
    }

    ~HandlerList() {
        for (auto* node = head.load(std::memory_order::acquire);node!=nullptr;) {
            auto* next = node->next;
            delete node;
            node = next;
        }
    }

};

struct SubscribeState {
    explicit SubscribeState(Signal mask):mask(mask){}

    /// 判断当前signal 是否能触发 当前slot
    bool triggered(Signal signal)const noexcept {
        return mask.contain(signal);
    }

    void notify(const Signal signal,SignalSet* self) {
        const auto selected = mask.select(signal);
        if (selected == Signal::None) {
            return;
        }

        // 这里是因为 forwarder 只能向上传递 父拦截的信号
        forwarder.invoke(selected);
        handlers.invoke(selected,self);
    }

    Signal get_mask() const {
        return mask.get();
    }

    void set_mask(const Signal signals_mask)noexcept {
        mask.set(signals_mask);
    }

    SignalMask mask;
    HandlerList handlers;
    SignalForwarder forwarder;
};
/// FIXME: 3. HandlerList::find<auto_emplace>() 也不是线程安全的
///  如果支持 unsubscribe，非 atomic next 很危险
///  node->next = oldHead; _slotsHead.compare_exchange_weak(oldHead, node); // 先初始化 再发布 node
///  之前的版本是侵入式的写法
struct SubscribeNode {
    explicit SubscribeNode(Signal mask,SubscribeNode* next=nullptr)
        :next(next),state(mask){}

    void releaseNodes(){
        for (SubscribeNode* node = next;node!= nullptr;) {
            auto* next_node = node->next;
            delete node;
            node = next_node;
        }
        /// NOTE: 使用 delete this 有一个绝对前提：
        /// 该对象必须是通过普通的 new 运算符在堆上分配的。
        delete this;
    }

    SubscribeNode* next;
    SubscribeState state;
};

class Slot {
public:
    explicit Slot(SignalSet* signal_set, const Signal mask=Signal::All)
        :_signalSet(signal_set->shared_from_this()),_state(signalSet()->registerSlot(mask)){}

    Slot(const Slot&) = delete;

    ~Slot() {
        // FIXME: 这个改动 当Slot析构的时候 他的回调也不能执行 但是我不知道这里是不是他故意保留的
        _state.set_mask(Signal::None);
        /// 原来的做法只有下面的操作
        delete _state.forwarder.handler.exchange(nullptr,std::memory_order::acq_rel);
    };

    void chainedSignal(SignalSet* self) {
        _state.forwarder.set(self);
    }

    SignalSet* signalSet() const noexcept { return _signalSet.get(); }
    Signal get_mask() const noexcept {
        return _state.get_mask();
    }


    template<typename ... Args>
    [[nodiscard]] bool emplace(Signal signal,Args&& ... args) {
        logicAssert(sizeof...(args) >=1,"不允许创建空信号的回调,目前版本args只能等于1 就是匿名函数类");
        logicAssert(std::popcount(static_cast<uint64_t>(signal)) == 1,"一个回调函数只允许绑定一个信号");

        if (!HandlerList::isMultiTriggerSignal(signal) && (signalSet()->state() & signal)) {
            // 不是多次触发的信号 但是信号被触发过了
            return false;
        }

        const uint8_t index = std::countr_zero(static_cast<uint64_t>(signal));
        auto old_handlerPtr = _state.handlers.find<true>(index);
        auto old_handler = old_handlerPtr->load(std::memory_order::acquire);
        if (old_handler == &HandlerList::emittedTag) {
            return false;
        }

        // 直接分配裸指针，并使用完美转发传递参数
        auto* new_handler = new HandlerList::Handler(std::forward<Args>(args)...);
        if (!old_handlerPtr->compare_exchange_strong(old_handler,new_handler,std::memory_order::release)) {
            delete new_handler;
            return false;
        }else {
            delete old_handler;
            return true;
        }
    }

    bool clear(Signal signal) {
        logicAssert(std::popcount(static_cast<uint64_t>(signal)) == 1,"一个回调函数只允许绑定一个信号");

        const uint8_t index = std::countr_zero(static_cast<uint64_t>(signal));
        auto old_handlerPtr = _state.handlers.find<false>(index);
        if (old_handlerPtr == nullptr) return false;

        auto old_handler = old_handlerPtr->load(std::memory_order::acquire);
        if (!old_handler || old_handler == &HandlerList::emittedTag) return false;

        if (!old_handlerPtr->compare_exchange_strong(old_handler,nullptr,std::memory_order::release)) {
            return false;
        }else {
            delete old_handler;
            return true;
        }
    }

    class MaskGuard {
    public:
        friend class Slot;
        ~MaskGuard() noexcept {
            _slot->_state.set_mask(static_cast<Signal>(_old_mask));
        }

        MaskGuard(Slot* slot,Signal new_mask)noexcept : _slot(slot),_old_mask(_slot->_state.get_mask()){
            auto mark = static_cast<uint64_t>(_old_mask) & static_cast<uint64_t>(new_mask);
            _slot->_state.set_mask(static_cast<Signal>(mark));
        }
        Slot* _slot;
        Signal _old_mask;
    };

    [[nodiscard]] MaskGuard setScopedMask(Signal signal)noexcept {
        return {this,signal};
    }

    /// - 检查当前slot监听的信号(mask) 是否被触发过（可能多次触发）
    /// - 检查 被slot 监听的 signal 信号 是否被 SignalSet 触发过
    /// - 如果信号signal 本身不被 slot 监听  返回false
    bool hasTriggered(const Signal signal) const noexcept {
        return _state.triggered(static_cast<Signal>(signalSet()->state() & signal));
    }

    bool canceled() const noexcept {
        return hasTriggered(Signal::Terminate);
    }

private:
    std::unordered_map<uint8_t,std::atomic<HandlerList::Handler*>*> _handlerTables;
    std::shared_ptr<SignalSet> _signalSet;
    SubscribeState& _state; // 引用就是指针
};


inline Signal SignalSet::emits(const Signal state) noexcept {
    if (state != Signal::None) {
        if (const Signal valid_signal = UpdateState(_state,state)) {
            for (auto* node = _slotsHead.load(std::memory_order::acquire);node!=nullptr;node = node->next) {
                node->state.notify(valid_signal,this);
            }
            return valid_signal;
        }
    }
    return Signal::None;
}

inline SubscribeState & SignalSet::registerSlot(Signal mask) {
    auto* next_node = _slotsHead.load(std::memory_order::acquire);
    auto* node = new SubscribeNode{mask,next_node};
    while (!_slotsHead.compare_exchange_weak(
        node->next,node,std::memory_order::release,std::memory_order::relaxed
    ));
    return node->state;
}

inline SignalSet::~SignalSet() {
    if (auto* node = _slotsHead.load(std::memory_order::acquire); node!= nullptr) {
        node->releaseNodes();
    }
}

class SignalException : public std::runtime_error {
private:
    Signal _signal;

public:
    explicit SignalException(const Signal signal, const std::string& msg = "")
        : std::runtime_error(msg), _signal(signal) {}
    Signal value() const { return _signal; }
};

struct SignalInspector {
    SignalInspector(Signal sign):_sign(sign){};

    template<typename ... Args>
    [[nodiscard]] bool bind(Slot* slot,Args&& ... args) noexcept {
        if (slot && !slot->emplace(_sign,std::forward<Args>(args)...)) {
            return false;
        }

        logicAssert(slot==nullptr,"slot为空");
        // 槽不存在 那么 回调一定是成功的啊
        return true;
    }

    bool isChecked(const Slot* slot) const noexcept {
        return slot && slot->hasTriggered(_sign);
    }

    void checkHasCanceled(Slot* slot,std::string error_msg = "") const {
        if (slot && !slot->clear(_sign) && slot->canceled()) {
            if (error_msg.empty()) {
                error_msg =
                    "async-simple signal triggered and throw exception, signal "
                    "no: " +
                    std::to_string(std::countr_zero(uint64_t{_sign}));
            }
            // TODO: may add option for user to wait signal handler finished?
            throw SignalException{_sign, error_msg};
        }
    }
    Signal _sign;
};

