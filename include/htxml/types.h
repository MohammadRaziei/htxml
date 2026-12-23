#pragma once

#include <cstddef>
#include <string>
#include <string_view>
#include <vector>

namespace htxml {

/// Namespace of an element. `other` keeps its URI in element::namespace_uri.
enum class ns : unsigned char { none, html, svg, mathml, other };

struct attribute {
    std::string name;
    std::string value;
};

struct element {
    std::string name;           ///< qualified name, e.g. "svg:rect" or "div"
    ns space = ns::none;
    std::string namespace_uri;
    std::vector<attribute> attributes;

    std::string_view local_name() const noexcept
    {
        const auto colon = name.find(':');
        return colon == std::string::npos ? std::string_view(name) : std::string_view(name).substr(colon + 1);
    }

    const std::string* find_attribute(std::string_view key) const noexcept
    {
        for(const auto& a : attributes)
            if(a.name == key)
                return &a.value;
        return nullptr;
    }
};

/// Byte offsets of an element in the input. [inner_begin, inner_end) is its markup content.
struct source_range {
    std::size_t begin = 0;
    std::size_t inner_begin = 0;
    std::size_t inner_end = 0;
    std::size_t end = 0;
};

struct parse_error {
    std::string message;
    std::size_t offset = 0;
    std::size_t line = 0;    ///< 1-based, 0 when there is no error
    std::size_t column = 0;  ///< 1-based, in bytes
};

struct parse_result {
    bool ok = true;
    parse_error error;
    explicit operator bool() const noexcept { return ok; }
};

} // namespace htxml
