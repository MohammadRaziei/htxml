#pragma once

#include "htxml/types.h"

#include <string>
#include <vector>

namespace htxml::detail {

/// A tag that owns its strings, while the HTML parser works on it.
struct tag {
    struct owned_attribute {
        std::string name, value;
    };

    std::string name;
    ns space = ns::none;
    std::string namespace_uri;
    std::vector<owned_attribute> attributes;

    const std::string* find_attribute(std::string_view key) const noexcept
    {
        for(const auto& a : attributes)
            if(a.name == key)
                return &a.value;
        return nullptr;
    }
};

} // namespace htxml::detail
