#pragma once

#include <initializer_list>
#include <string_view>

namespace htxml::detail {

inline bool one_of(std::string_view name, std::initializer_list<std::string_view> list) noexcept
{
    for(auto item : list)
        if(item == name)
            return true;
    return false;
}

/// Elements that never have content.
inline bool is_void_element(std::string_view name) noexcept
{
    return one_of(name, {"area", "base", "br", "col", "embed", "hr", "img", "input", "link", "meta", "source", "track", "wbr"});
}

} // namespace htxml::detail
