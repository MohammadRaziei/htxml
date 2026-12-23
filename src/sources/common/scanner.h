#pragma once

#include "htxml/types.h"

#include <cstddef>
#include <string>
#include <string_view>

namespace htxml::detail {

inline bool is_space(char c) noexcept { return c == ' ' || c == '\t' || c == '\n' || c == '\r' || c == '\f'; }
inline bool is_alpha(char c) noexcept { return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z'); }
inline bool is_digit(char c) noexcept { return c >= '0' && c <= '9'; }
inline bool is_name_start(char c) noexcept
{
    return is_alpha(c) || c == '_' || c == ':' || static_cast<unsigned char>(c) >= 0x80;
}
inline bool is_name_char(char c) noexcept { return is_name_start(c) || is_digit(c) || c == '-' || c == '.'; }

std::string to_lower(std::string_view text);
/// CRLF and lone CR become LF.
std::string normalize_newlines(std::string_view text);
parse_result make_error(std::string_view input, std::size_t offset, std::string message);

/// A read position over the input.
struct scanner {
    std::string_view input;
    std::size_t pos = 0;

    bool done() const noexcept { return pos >= input.size(); }
    char peek(std::size_t ahead = 0) const noexcept { return pos + ahead < input.size() ? input[pos + ahead] : '\0'; }

    bool starts_with(std::string_view s) const noexcept { return input.substr(pos, s.size()) == s; }
    bool consume(std::string_view s) noexcept
    {
        if(!starts_with(s))
            return false;
        pos += s.size();
        return true;
    }

    bool skip_space() noexcept
    {
        const auto start = pos;
        while(!done() && is_space(input[pos]))
            ++pos;
        return pos != start;
    }

    /// Reads an XML name; empty when the current byte cannot start one.
    std::string_view read_name() noexcept;
    /// Reads up to `end` and consumes it. False (position unchanged) when `end` is missing.
    bool read_until(std::string_view end, std::string_view& out) noexcept;
};

} // namespace htxml::detail
