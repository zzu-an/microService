#pragma once
#include <assert.h>
#include "Signal.hh"


class LazyLocalBase{
protected:
    LazyLocalBase(char* typeinfo)
        : _typeinfo(typeinfo){
        logicAssert(typeinfo != nullptr,"类型信息不能为空");
    };
public:
    LazyLocalBase(LazyLocalBase&&) = default;
    LazyLocalBase(SignalSet* signal_set,Signal signals=Signal::All)
        :_typeinfo(nullptr),_slot(std::make_unique<Slot>(signal_set,signals)){}


    const char* getTypeTag() const noexcept { return _typeinfo; }
    Slot* getSlot() const noexcept { return _slot.get(); }

    void forbidSignal() noexcept {
        _slot.reset(); // 等效于 _slot = nullptr;
    }

    virtual ~LazyLocalBase()= default;

    friend void moveSlotFromContinuation(LazyLocalBase*,LazyLocalBase*);

protected:
    char* _typeinfo;
    std::unique_ptr<Slot> _slot;
};

template <typename T>
const T* dynamicCast(const LazyLocalBase* base) noexcept {
    assert(base != nullptr);
    if constexpr (std::is_same_v<T, LazyLocalBase>) {
        return base;
    } else {
        if (T::classof(base)) {
            return static_cast<T*>(base);
        } else {
            return nullptr;
        }
    }
}
template <typename T>
T* dynamicCast(LazyLocalBase* base) noexcept {
    assert(base != nullptr);
    if constexpr (std::is_same_v<T, LazyLocalBase>) {
        return base;
    } else {
        if (T::classof(base)) {
            return static_cast<T*>(base);
        } else {
            return nullptr;
        }
    }
}