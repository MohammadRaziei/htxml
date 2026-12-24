#pragma once

#include <cstddef>
#include <string>
#include <string_view>

namespace htxml {

/// Namespace of an element. `other` keeps its URI in namespace_uri().
enum class ns : unsigned char { none, html, svg, mathml, other };

// element, event and node answer the same questions the same way: name(), space(), namespace_uri(),
// attributes() and attribute(name); each attribute has name() and value().

class attribute {
public:
    attribute() = default;
    attribute(std::string_view name, std::string_view value) noexcept : m_name(name), m_value(value) {}
    std::string_view name() const noexcept { return m_name; }
    std::string_view value() const noexcept { return m_value; }

private:
    std::string_view m_name, m_value;
};

class attribute_list {
public:
    attribute_list() = default;
    attribute_list(const attribute* first, std::size_t size) noexcept : m_first(first), m_size(size) {}
    const attribute* begin() const noexcept { return m_first; }
    const attribute* end() const noexcept { return m_first + m_size; }
    std::size_t size() const noexcept { return m_size; }
    bool empty() const noexcept { return m_size == 0; }
    const attribute& operator[](std::size_t i) const noexcept { return m_first[i]; }

    /// The attribute called `name`, or null.
    const attribute* find(std::string_view name) const noexcept
    {
        for(const attribute& a : *this)
            if(a.name() == name)
                return &a;
        return nullptr;
    }

private:
    const attribute* m_first = nullptr;
    std::size_t m_size = 0;
};

/// An element as a sax_handler sees it. It views the parser's memory: copy what must outlive the callback.
class element {
public:
    element(std::string_view name, ns space, std::string_view namespace_uri, attribute_list attributes = {}) noexcept
        : m_name(name), m_uri(namespace_uri), m_attributes(attributes), m_space(space)
    {
    }

    std::string_view name() const noexcept { return m_name; }  ///< qualified, e.g. "svg:rect" or "div"
    std::string_view local_name() const noexcept
    {
        const auto colon = m_name.find(':');
        return colon == std::string_view::npos ? m_name : m_name.substr(colon + 1);
    }
    ns space() const noexcept { return m_space; }
    std::string_view namespace_uri() const noexcept { return m_uri; }
    /// Empty in on_end().
    attribute_list attributes() const noexcept { return m_attributes; }
    const htxml::attribute* attribute(std::string_view name) const noexcept { return m_attributes.find(name); }

private:
    std::string_view m_name, m_uri;
    attribute_list m_attributes;
    ns m_space;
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
