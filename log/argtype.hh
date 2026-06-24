/************************************************************************
 * 文件名：argtype.hh
 * 
 * 描述：
 *   - fmt目前不允许是字符串 如果你写字符串 自己承担生命周期的问题
 * 接口：
 *   - None
 ************************************************************************/
#pragma once
#include <mutex>
#include <string_view>
#include <vector>


enum class ArgType:uint8_t {
    INT=1,
    SIZE_T=2,
    DOUBLE=3,
    STRING_VIEW=4,

};



struct Arg {
    ArgType type;
    union {
        int i;
        double d;
        size_t u;
        struct {
            const char* data;
            uint32_t len;

            std::string_view convert_string_view() {
                return {data,len};
            }
        } str;
    };
};

constexpr std::string_view argTypeToString(const ArgType type) {
    switch (type) {
        case ArgType::INT: return "INT";
        case ArgType::DOUBLE: return "DOUBLE";
        case ArgType::STRING_VIEW: return "STRING_VIEW";
        case ArgType::SIZE_T: return "SIZE_T";
        default: return "UNKNOWN";
    }
}

template<typename T>
Arg make_arg(T&& value) {
    using U = std::remove_cvref_t<T>;

    if constexpr (std::is_same_v<U, int>) {
        return Arg{.type = ArgType::INT, .i = value};
    }else if constexpr (std::is_same_v<U, size_t>) {
        return Arg{.type = ArgType::SIZE_T, .u = value};
    }
    else if constexpr (std::is_same_v<U, double>) {
        return Arg{.type =ArgType::DOUBLE, .d = value};
    }
    else if constexpr (std::is_same_v<U, std::string>) {
        return Arg{
            .type = ArgType::STRING_VIEW,
            .str = {value.data(), static_cast<uint32_t>(value.size())}
        };
    }
    else if constexpr (std::is_same_v<U, std::string_view>) {
        return Arg{
            .type =ArgType::STRING_VIEW,
            .str = {value.data(), static_cast<uint32_t>(value.size())}
        };
    }
    else if constexpr (
        std::is_pointer_v<U> &&
        std::is_same_v<std::remove_cv_t<std::remove_pointer_t<U>>, char>
    ) {
        return Arg{
            .type =ArgType::STRING_VIEW,
            .str = {value, static_cast<uint32_t>(strlen(value))}
        };
    }
    else if constexpr (
        std::is_array_v<U> &&
        std::is_same_v<std::remove_cv_t<std::remove_extent_t<U>>, char>
    ) {
        return Arg{
            .type =ArgType::STRING_VIEW,
            .str = {value, static_cast<uint32_t>(strlen(value))}
        };
    }
    else {
        static_assert(sizeof(T) == 0, "Unsupported type");
    }
}

/// 匿名函数可能会被内联展开了
template<typename ... Args>
uint32_t total_size_and_pack(std::vector<Arg>& out,Args&& ... args) {
    uint32_t total = 0;
    (
        ([&]() {
            Arg a = make_arg(std::forward<Args>(args));
            // out.emplace_back(a);
            switch (a.type) {
                case ArgType::SIZE_T:
                    total += sizeof(size_t);
                    break;
                case ArgType::INT:
                    total += sizeof(int);
                    break;
                case ArgType::DOUBLE:
                    total += sizeof(double);
                    break;
                case ArgType::STRING_VIEW:
                    total += sizeof(uint32_t)+a.str.len;
                    break;
            }
        }()),...
    );
    return total;
}





