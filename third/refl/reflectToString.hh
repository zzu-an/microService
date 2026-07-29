/************************************************************************
 * 文件名：reflectToString.hh
 * 
 * 描述：
 *   - None 
 * 接口：
 *   - None
 ************************************************************************/
#pragma once
#include <sstream>
#include <string>
#include "refl.hpp"


template<typename T>

std::string dump_value(const T& obj);

template<typename T>

std::string dump_object(const T& obj) {

    std::ostringstream oss;

    oss << "{";

    bool first = true;

    refl::util::for_each(refl::reflect<T>().members, [&](auto member) {

        if (!first) {

            oss << ", ";

        }

        first = false;

        oss << member.name.c_str() << ": ";

        oss << dump_value(member(obj));

    });

    oss << "}";

    return oss.str();

}

template<typename T>
std::string dump_value(const T& obj) {
    using U = std::decay_t<T>;

    if constexpr (std::is_same_v<U, std::string>) {
        return "\"" + obj + "\"";
    } else if constexpr (std::is_same_v<U, char>) {
        return std::string("'") + obj + "'";
    } else if constexpr (std::is_arithmetic_v<U>) {
        return std::to_string(obj);
    } else if constexpr (refl::trait::is_reflectable_v<U>) {
        return dump_object(obj);
    } else {
        return "<unsupported>";
    }
}
